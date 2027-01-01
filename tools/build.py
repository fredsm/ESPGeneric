"""Small native ESP-IDF frontend; all firmware selection uses the existing resolver."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import os

# Support both "python tools/build.py" and "python -m tools.build".
if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.board_profiles import ROOT, memory_options, ProfileError, exact_keys, load_registry, read_json, require, resolve as resolve_board, slug
from tools.build_selection import MODES, load_modules, load_presets, resolve as resolve_composition, validate_list

from tools.resource_config import validate_resources

SDK_VERSION = "v5.5.2"
PROFILE_KEYS = {"schema_version", "board", "variant", "mode", "preset",
                "features", "drivers", "exclude"}
CONFIGURATION_CATALOG = ROOT / "profiles/firmware-configurations.json"
REQUIRED_ARTIFACTS = ("espgeneric.bin", "espgeneric.elf", "bootloader/bootloader.bin",
                      "partition_table/partition-table.bin", "flasher_args.json",
                      "sdkconfig", "build-profile.json", "generated/board/selection.json",
                      "generated/composition/selection.json")


def parse_ids(values):
    return [item.strip() for value in values for item in value.split(",")]


def validate_profile(profile):
    require(isinstance(profile, dict) and type(profile.get("schema_version")) is int and
            profile["schema_version"] in (1, 2),
            "unsupported build profile schema version")
    physical = profile["schema_version"] == 2
    keys = (PROFILE_KEYS - {"variant"}) | {"enable_psram"} if physical else PROFILE_KEYS
    if "resources" in profile:
        validate_resources(profile["resources"])
        keys = keys | {"resources"}
    exact_keys(profile, keys | ({"id"} if "id" in profile else set()), "build profile")
    if physical:
        require(type(profile["enable_psram"]) is bool, "enable_psram must be boolean")
    else:
        require(slug(profile["variant"]), "invalid profile variant")
    if "id" in profile:
        require(slug(profile["id"]), "invalid profile id")
    for key in ("board", "preset"):
        require(slug(profile[key]), f"invalid profile {key}")
    require(isinstance(profile["mode"], str) and profile["mode"] in MODES, "invalid build mode")
    for key in ("features", "drivers", "exclude"):
        validate_list(profile[key], slug, key)
    return profile


def resolve_request(boards, modules, presets, request, target=""):
    validate_profile(request)
    board = resolve_board(boards, request["board"], request.get("variant", ""), target,
                          enable_psram=request.get("enable_psram"))
    composition = resolve_composition(
        modules, presets, board, request["mode"], request["preset"],
        request["features"], request["drivers"], request["exclude"], resources=request.get("resources"))
    return board, composition


def load_configurations(boards, modules, presets, path=None):
    """A catalog is an array of standalone profiles with unique IDs.

    Validate every entry with the same resolver; keep the original objects
    (including list order) for direct save/reload and artifact provenance.
    """
    entries = read_json(CONFIGURATION_CATALOG if path is None else path)
    require(isinstance(entries, list) and entries, "firmware configuration catalog must be a nonempty array")
    configurations = {}
    for entry in entries:
        validate_profile(entry)
        require("id" in entry, "firmware configuration requires an id")
        ident = entry["id"]
        require(ident not in configurations, f"duplicate firmware configuration: {ident}")
        resolve_request(boards, modules, presets, entry)
        configurations[ident] = entry
    return configurations


def request_for(board, mode, preset, features, drivers, exclude, resources=None):
    memory = ({"schema_version": 2, "enable_psram": bool(board["memory"]["psram_mb"])}
              if board["schema_version"] == 3 else
              {"schema_version": 1, "variant": board["memory"]["id"]})
    return {**memory, **({"resources": resources} if resources else {}), "board": board["id"],
            "mode": mode, "preset": preset, "features": sorted(features),
            "drivers": sorted(drivers), "exclude": sorted(exclude)}


def select_menu(label, options, default=None, ask=input, emit=print):
    require(bool(options), f"no choices for {label}")
    emit(label)
    for index, (value, description) in enumerate(options, 1):
        marker = " [default]" if value == default else ""
        emit(f"  {index}. {description}{marker}")
    while True:
        choice = ask("Select number" + (" (Enter for default)" if default else "") + ": ").strip()
        if not choice and default is not None:
            return default
        if choice.isascii() and choice.isdigit() and 1 <= int(choice) <= len(options):
            return options[int(choice) - 1][0]
        emit("Invalid selection; enter a listed number.")


def interactive_request(boards, modules, presets, ask=input, emit=print):
    board_id = select_menu("Board", [(ident, f"{b['name']} ({ident})")
                                      for ident, b in sorted(boards.items())], ask=ask, emit=emit)
    definition = boards[board_id]
    options = memory_options(definition)
    if definition["schema_version"] == 3:
        emit(physical_summary(definition))
        choices = [(v["id"], "Enabled" if v["psram_mb"] else "Disabled") for v in options]
        variant = select_menu("Enable PSRAM", choices, options[0]["id"], ask, emit)
    else:
        variant = select_menu("Memory variant", [
            (v["id"], f"{v['id']} - flash {v['flash_mb']} MiB, PSRAM {v['psram_mb']} MiB ({v['psram_mode']})")
            for v in options], definition["default_variant"], ask, emit)
    board = resolve_board(boards, board_id, variant)
    mode = select_menu("Build mode", [(m, m) for m in sorted(MODES)],
                       "board-specific", ask, emit)
    preset = select_menu("Preset", [(p, p) for p in sorted(presets)], "minimal", ask, emit)
    for kind in ("feature", "driver"):
        emit(f"Available {kind} IDs (subject to dependency and hardware checks):")
        for ident, module in sorted(modules.items()):
            if module["kind"] == kind and board["target"] in module["targets"] and mode in module["modes"]:
                emit(f"  {ident}")
        if kind == "feature":
            features = parse_ids([value]) if (value := ask("Additional features (comma-separated, Enter for none): ").strip()) else []
        else:
            drivers = parse_ids([value]) if (value := ask("Additional drivers (comma-separated, Enter for none): ").strip()) else []
    excluded = ask("Exclude optional modules (comma-separated, Enter for none): ").strip()
    return request_for(board, mode, preset, features, drivers, parse_ids([excluded]) if excluded else [])


def physical_summary(board):
    chip = board["installed_memory"]
    size = ("unknown" if chip["psram_mb"] is None else
            f"{chip['psram_mb']} MiB {chip['psram_mode']} ({chip['psram_status']})")
    revision = " / " + board["p4_revision_family"] if "p4_revision_family" in board else ""
    return f"Flash {chip['flash_mb']} MiB, installed PSRAM {size}{revision}"


def memory_label(profile):
    if "variant" in profile:
        return profile["variant"]
    return "PSRAM on" if profile["enable_psram"] else "PSRAM off"


def interactive_selection(boards, modules, presets, ask=input, emit=print):
    source = select_menu("Firmware selection", [("custom", "Custom board and feature selection"),
                         ("catalog", "Predefined firmware configuration")], "custom", ask, emit)
    if source == "custom":
        return interactive_request(boards, modules, presets, ask, emit)
    configurations = load_configurations(boards, modules, presets)
    ident = select_menu("Firmware configuration", [(k, f"{k} ({v['board']} / {memory_label(v)})")
                        for k, v in sorted(configurations.items())], ask=ask, emit=emit)
    return configurations[ident]


def build_relative(board, composition):
    # Full identity is validated by CMake even if a truncated name collides.
    return Path("build") / board["id"] / board["memory"]["id"] / (
        f"{composition['mode']}-{composition['preset']}-{composition['fingerprint'][:16]}")


def safe_build_path(root, relative):
    root = root.resolve()
    path = root / relative
    require(path.is_relative_to(root / "build") and path.resolve() == path,
            "build directory must be inside the repository's build tree (no symlinks)")
    return path


def save_profile(path, request):
    path.parent.mkdir(parents=True, exist_ok=True)
    # Explicitly selected path; do not overwrite existing user files.
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(request, stream, indent=2, sort_keys=True)
        stream.write("\n")


def native_idf():
    """Use the active ESP-IDF environment, never install or download SDKs."""
    idf_path = os.environ.get("IDF_PATH")
    require(idf_path, f"activate ESP-IDF {SDK_VERSION} before native actions")
    script = Path(idf_path) / "tools" / "idf.py"
    require(script.is_file(), f"ESP-IDF idf.py not found at {script}")
    command = [sys.executable, str(script.resolve())]
    result = subprocess.run(command + ["--version"], cwd=ROOT, check=True,
                            capture_output=True, text=True)
    version = (result.stdout + result.stderr).strip()
    require(re.search(r"(?m)^ESP-IDF\s+" + re.escape(SDK_VERSION) + r"\s*$", version),
            f"expected ESP-IDF {SDK_VERSION}; detected {version}")
    return command


def native_arguments(build, board, request, action, port=None):
    options = {
        "ESPGENERIC_RESOURCE_PROFILE": str(build / "firmware-input.json") if request.get("resources") else "",
        "IDF_TARGET": board["target"], "ESPGENERIC_BOARD": board["id"],
        "ESPGENERIC_MEMORY": board["memory"]["id"], "ESPGENERIC_MODE": request["mode"],
        "ESPGENERIC_PRESET": request["preset"], "ESPGENERIC_FEATURES": ",".join(request["features"]),
        "ESPGENERIC_DRIVERS": ",".join(request["drivers"]),
        "ESPGENERIC_EXCLUDE": ",".join(request["exclude"]), "SDKCONFIG": str(build / "sdkconfig"),
    }
    arguments = ["-B", str(build)] + [f"-D{k}={v}" for k, v in options.items()]
    if port:
        arguments += ["-p", port]
    arguments += [{"configure": "reconfigure"}.get(action, action)]
    if action == "size":
        arguments += ["--format", "text", "--output-file", str(build / "size-table.txt")]
    return arguments


def check_existing_identity(build, board, composition):
    for path, expected in ((build / "generated/board/selection.json", board),
                           (build / "generated/composition/selection.json", composition)):
        if path.exists():
            require(read_json(path) == expected,
                    "existing build has a different identity; use native clean/fresh directory")
        elif (build / "sdkconfig").exists():
            raise ProfileError("existing SDK configuration lacks selection identity; use a fresh build directory")


def check_completed_identity(build, board, composition):
    check_existing_identity(build, board, composition)
    for relative in ("generated/board/selection.json", "generated/composition/selection.json"):
        require((build / relative).is_file(), f"missing build identity: {relative}")


def sha256_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(64 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def write_resolved_profile(build, request):
    path = build / "build-profile.json"
    require(not path.is_symlink(), "generated profile must not be a symlink")
    path.write_text(json.dumps(request, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def report_artifacts(build, board, composition, request):
    check_completed_identity(build, board, composition)
    if "layout" in composition:
        from tools.flash_layout import verify_image
        from tools.verify_composition import verify_partitions
        from tools.verify_stage0 import verify_flash_args
        verify_image(composition, (build / "espgeneric.bin").stat().st_size)
        modules = composition["selected"]
        flags = ("ota" in modules, "ota-single" in modules, "firmware-recovery-https" in modules)
        verify_partitions((build / "partition_table/partition-table.bin").read_bytes(),
                          "storage-flash" in modules, board["memory"]["flash_mb"], *flags,
                          layout=composition["layout"])
        verify_flash_args(build, board, *flags, layout=composition["layout"])
    write_resolved_profile(build, request)
    artifacts = []
    from tools.ota_profile import artifact_paths
    for relative in artifact_paths(REQUIRED_ARTIFACTS, composition):
        path = build / relative
        require(path.is_file() and path.resolve().is_relative_to(build) and path.stat().st_size > 0,
                f"missing or invalid firmware artifact: {relative}")
        artifacts.append({"path": relative, "bytes": path.stat().st_size, "sha256": sha256_file(path)})
    report = {"schema_version": 1, "sdk": SDK_VERSION, "board": board["id"],
              "variant": board["memory"]["id"], "target": board["target"],
              "composition_fingerprint": composition["fingerprint"], "artifacts": artifacts}
    output = build / "artifacts.json"
    require(not output.is_symlink(), "artifact manifest must not be a symlink")
    output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return report


def invalidate_report(build):
    output = build / "artifacts.json"
    if output.exists() or output.is_symlink():
        require(output.is_file() and not output.is_symlink(), "invalid artifact manifest")
        output.unlink()


def print_plan(board, composition, relative):
    memory = board["memory"]
    print(f"Board: {board['id']} / {memory['id']} ({board['target']})")
    if "installed_memory" in board:
        print(physical_summary(board))
    print(f"Flash: {memory['flash_mb']} MiB; configured PSRAM: {memory['psram_mb']} MiB ({memory['psram_mode']})")
    print(f"Mode: {composition['mode']}; preset: {composition['preset']}")
    print("Optional modules: " + (", ".join(composition["selected"]) or "none"))
    for pool, categories in sorted(composition.get("resources", {}).items()):
        if pool in ("flash", "cpu", "pressure"):
            print(f"{pool} settings: {categories}")
            continue
        groups = [v for k, v in categories.items() if k != "reserve_bytes"]
        members = sum(len(category.get("members", {})) for category in groups)
        print(f"Runtime {pool} budgets: {len(groups)} categories, {members} members")
    print(f"Build directory: {relative.as_posix()}")
    if not board["routing_verified"]:
        print("Board routing is unverified; check physical hardware before flashing.")


def parser_for():
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group()
    for flag, value, help_text in (
        ("list-boards", "list-boards", "List boards and memory variants"),
        ("list-features", "list-features", "List optional features"),
        ("list-drivers", "list-drivers", "List optional drivers"),
        ("list-presets", "list-presets", "List presets"),
        ("list-configurations", "list-configurations", "List named firmware configurations"),
        ("validate", "validate", "Resolve configuration without ESP-IDF or writes (unless saving a profile)"),
        ("print-build-dir", "print-build-dir", "Print only the repository-relative output directory"),
        ("configure", "configure", "Run native idf.py reconfigure"),
        ("clean", "clean", "Run native idf.py clean in the selected build directory"),
        ("flash", "flash", "Explicitly build and flash the selected firmware"),
        ("monitor", "monitor", "Run native serial monitor for the selected build"),
        ("size", "size", "Run native idf.py size"),
    ):
        action.add_argument("--" + flag, dest="action", action="store_const", const=value, help=help_text)
    parser.set_defaults(action="build")
    parser.add_argument("--board")
    memory = parser.add_mutually_exclusive_group()
    memory.add_argument("--memory", "--variant", dest="variant")
    memory.add_argument("--psram", choices=("on", "off"), help="Enable or disable installed PSRAM on an exact board")
    parser.add_argument("--target")
    parser.add_argument("--mode", choices=sorted(MODES))
    parser.add_argument("--preset")
    parser.add_argument("--enable", "--feature", dest="features", action="append", default=[])
    parser.add_argument("--driver", dest="drivers", action="append", default=[])
    parser.add_argument("--exclude", action="append", default=[])
    parser.add_argument("--profile", type=Path)
    parser.add_argument("--configuration", help="Select a named firmware configuration")
    parser.add_argument("--save-profile", type=Path, help="Write a reusable JSON profile; never overwrite")
    parser.add_argument("--interactive", action="store_true")
    parser.add_argument("--port", help="Explicit serial port, required for flash/monitor")
    return parser


def main(argv=None):
    args = parser_for().parse_args(argv)
    try:
        boards, modules = load_registry(), load_modules()
        presets = load_presets(modules)
        explicit = any([args.board, args.variant, args.psram, args.target, args.mode, args.preset,
                        args.features, args.drivers, args.exclude])
        if args.action.startswith("list-"):
            require(not (explicit or args.profile or args.configuration is not None or args.interactive or args.save_profile or args.port),
                    "list action does not accept configuration or serial options")
            if args.action == "list-boards":
                for ident, board in sorted(boards.items()):
                    description = (physical_summary(board) if board["schema_version"] == 3 else
                                   ", ".join(v["id"] for v in memory_options(board)))
                    print(f"{ident} ({board['target']}): {description}")
            elif args.action == "list-presets":
                for ident, preset in sorted(presets.items()):
                    print(f"{ident}: " + (", ".join(preset["features"] + preset["drivers"]) or "minimal"))
            elif args.action == "list-configurations":
                for ident, entry in sorted(load_configurations(boards, modules, presets).items()):
                    print(f"{ident}: {entry['board']} / {memory_label(entry)}")
            else:
                kind = "feature" if args.action == "list-features" else "driver"
                for ident, module in sorted(modules.items()):
                    if module["kind"] == kind:
                        print(f"{ident}: {', '.join(module['targets'])}; requires: " +
                              (", ".join(module["requires"]) or "none"))
            return 0
        require(not (args.profile and (explicit or args.interactive or args.configuration is not None)),
                "--profile cannot be mixed with selection options")
        require(not (args.configuration is not None and (explicit or args.interactive)),
                "--configuration cannot be mixed with selection options")
        require(not (args.interactive and explicit), "--interactive cannot be mixed with explicit selection")
        require(args.action in {"flash", "monitor"} or not args.port, "--port requires flash or monitor")
        require(args.action not in {"flash", "monitor"} or args.port, "--flash and --monitor require an explicit --port")
        if args.profile:
            request = validate_profile(read_json(args.profile))
        elif args.configuration is not None:
            configurations = load_configurations(boards, modules, presets)
            require(args.configuration in configurations, f"unknown firmware configuration: {args.configuration}")
            request = configurations[args.configuration]
        elif args.interactive or (not explicit and sys.stdin.isatty()):
            require(sys.stdin.isatty(), "interactive selection requires a terminal")
            request = interactive_selection(boards, modules, presets)
        else:
            require(args.board or args.target, "select --board, --target, --profile, --configuration or --interactive")
            board = resolve_board(boards, args.board or "", args.variant or "", args.target or "",
                                  enable_psram=None if args.psram is None else args.psram == "on")
            request = request_for(board, args.mode or "board-specific", args.preset or "minimal",
                                  parse_ids(args.features), parse_ids(args.drivers), parse_ids(args.exclude))
        board, composition = resolve_request(boards, modules, presets, request, args.target or "")
        if "id" not in request:
            # Preserve the legacy canonical output for unnamed profiles.
            # Named profiles are literal catalog objects and must not be sorted/rebuilt.
            request = request_for(board, request["mode"], request["preset"], request["features"],
                                  request["drivers"], request["exclude"], request.get("resources"))
        relative = build_relative(board, composition)
        build = safe_build_path(ROOT, relative)
        if args.action == "print-build-dir":
            require(not args.save_profile, "--print-build-dir does not write profiles")
            print(relative.as_posix())
            return 0
        print_plan(board, composition, relative)
        if args.save_profile:
            save_profile(args.save_profile, request)
            print(f"Saved profile: {args.save_profile}")
        if args.action == "validate":
            return 0
        check_existing_identity(build, board, composition)
        if args.action in {"clean", "monitor"}:
            check_completed_identity(build, board, composition)
        if args.action == "monitor":
            require((build / "espgeneric.elf").is_file(), "build firmware before monitoring")
        if args.action == "size":
            size_report = build / "size-table.txt"
            require(not size_report.is_symlink(), "invalid native size report path")
            if size_report.exists():
                require(size_report.is_file(), "invalid native size report")
                size_report.unlink()
        if args.action == "flash":
            require("layout" not in composition, "adaptive layout requires separate initial provisioning")
            require("ota-single" not in composition["selected"], "single-slot main is release-only; provision independent recovery")
        command = native_idf() + native_arguments(build, board, request, args.action, args.port)
        if args.action in {"build", "flash", "clean", "size", "configure"}:
            # A report describes the last verified build, not a failed/partial operation.
            invalidate_report(build)
        if args.action == "flash":
            print("Flashing is explicitly requested. Verify board wiring, memory and chip revision first.")
        if request.get("resources") and args.action != "clean":
            build.mkdir(parents=True, exist_ok=True)
            snapshot = build / "firmware-input.json"
            require(not snapshot.is_symlink(), "invalid firmware input path")
            if not snapshot.exists() or read_json(snapshot) != request:
                snapshot.write_text(json.dumps(request, sort_keys=True), encoding="utf-8")
        result = subprocess.run(command, cwd=ROOT)
        if result.returncode:
            return result.returncode
        if args.action == "size":
            require(size_report.is_file() and size_report.stat().st_size > 0,
                    "native SDK did not generate its size report")
            print(size_report.read_text(encoding="utf-8"), end="\n")
        if args.action in {"build", "flash", "size"}:
            report = report_artifacts(build, board, composition, request)
            print("Verified build artifacts:")
            for item in report["artifacts"]:
                print(f"  {item['path']} ({item['bytes']} bytes)")
            print(f"Artifact manifest: {(relative / 'artifacts.json').as_posix()}")
        elif args.action == "configure":
            check_completed_identity(build, board, composition)
            write_resolved_profile(build, request)
            print("Native SDK configuration generated.")
        return 0
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        print(f"Build utility: {error}", file=sys.stderr)
        return 1
    except (KeyboardInterrupt, EOFError):
        print("Build selection cancelled.", file=sys.stderr)
        return 130


if __name__ == "__main__":
    sys.exit(main())
