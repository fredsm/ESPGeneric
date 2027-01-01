"""Offline checks of generated profiles and optional matched native service builds."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from tools import board_profiles, build_selection
from tools.board_profiles import ROOT, TARGETS, read_json, require
from tools.build import build_relative, load_configurations, request_for, resolve_request
from tools.ci_matrix import load_cases
from tools.ota_profile import compatibility_id
from tools.verify_stage0 import parse_size_report, verify_artifacts, verify_flash_args


def check_generated(board, selection, root):
    generated = root / build_relative(board, selection) / "generated"
    hardware, firmware = generated / "board", generated / "composition"
    board_profiles.generate(board, hardware)
    build_selection.generate(selection, firmware)
    require(read_json(hardware / "selection.json") == board and
            read_json(firmware / "selection.json") == selection and
            selection["board_fingerprint"] == board["fingerprint"], "profile identity changed")
    header = (hardware / "eg_board_generated.h").read_text().splitlines()
    for pool in ("flash", "psram"):
        mb = board["memory"][pool + "_mb"]
        require(f"#define EG_BOARD_{pool.upper()}_MB {mb}" in header, "wrong generated capacity")
    flags = (firmware / "eg_features_generated.h").read_text().splitlines()
    for feature in selection["selected"]:
        require(f"#define {build_selection.macro_name(feature)} 1" in flags, "missing feature")
    if {"ota", "ota-single"}.intersection(selection["selected"]):
        require(f'#define EG_OTA_COMPATIBILITY_ID "{compatibility_id(selection)}"' in flags,
                "wrong OTA identity")
    runtime = set(selection.get("resources", {})) - {"flash", "cpu", "pressure"}
    require((firmware / "eg_budget_generated.c").exists() == bool(runtime), "wrong budget linkage")


def catalog():
    boards = board_profiles.load_registry()
    modules = build_selection.load_modules()
    presets = build_selection.load_presets(modules)
    return boards, modules, presets, load_configurations(boards, modules, presets)


def capacity_profiles(boards, modules, presets, configs):
    """Use the same storage and A/B workload across all declared memory options."""
    identities = set()
    for name, raw in boards.items():
        key = "devkitc-s3" if raw["target"] == "esp32s3" else "guition-p4"
        demo = configs[key + "-adaptive-demo"]
        for option in board_profiles.memory_options(raw):
            board = board_profiles.resolve(boards, name, option["id"])
            request = request_for(board, demo["mode"], demo["preset"], demo["features"],
                                  demo["drivers"], demo["exclude"], demo["resources"])
            resolved, selection = resolve_request(boards, modules, presets, request)
            require(board == resolved, "memory option did not round-trip")
            layout = selection["layout"]
            require(layout["end"] <= option["flash_mb"] * 1024**2 and layout["data_bytes"] > 0,
                    "storage layout exceeds capacity")
            identity = compatibility_id(selection)
            require(identity not in identities, "distinct boards or memory options share OTA identity")
            identities.add(identity)
            yield board, selection


def regression():
    boards, modules, presets, configs = catalog()
    counts = Counter()
    with tempfile.TemporaryDirectory() as tmp:
        def inspect(row, board, selection):
            check_generated(board, selection, Path(tmp))
            counts[board["target"]] += 1
            if row["fixture"]:
                counts["fixtures"] += 1

        for board, selection in capacity_profiles(boards, modules, presets, configs):
            check_generated(board, selection, Path(tmp))
            counts["capacity_profiles"] += 1
        load_cases(inspect_case=inspect)
        for request in configs.values():
            board, selection = resolve_request(boards, modules, presets, request)
            check_generated(board, selection, Path(tmp))
            counts["named"] += 1
    return dict(counts)


def measure(board, selection):
    build = (ROOT / build_relative(board, selection)).resolve()
    for name, expected in (("board", board), ("composition", selection)):
        require(read_json(build / "generated" / name / "selection.json") == expected,
                f"wrong {name} in {build}")
    verify_artifacts(build, board, selection)
    require("ota" in selection["selected"], "expected A/B service workload")
    verify_flash_args(build, board, ota=True, layout=selection.get("layout"))
    subprocess.run([sys.executable, "-m", "tools.verify_composition", str(build),
                    "--expect=" + ",".join(selection["selected"]), "--mode", selection["mode"]],
                   cwd=ROOT, stdout=sys.stderr, check=True)
    prefix = "xtensa-esp32s3" if board["target"] == "esp32s3" else "riscv32-esp"
    symbols = subprocess.check_output([prefix + "-elf-nm", "--defined-only", str(build / "espgeneric.elf")],
                                      text=True)
    linked = {line.split()[-1] for line in symbols.splitlines() if line.strip()}
    for name in ("eg_work_pressure", "eg_work_page", "eg_budget_bounds"):
        require((name in linked) == bool(selection.get("resources")), f"unexpected linkage of {name}")
    size = subprocess.check_output([sys.executable, "-m", "esp_idf_size", "--ng", "--no-color",
                                    str(build / "espgeneric.map")], stderr=subprocess.STDOUT)
    result = parse_size_report(size.decode("utf-8"))
    result["bin"] = (build / "espgeneric.bin").stat().st_size
    return result


def compare(target, rebuild):
    boards, modules, presets, configs = catalog()
    name = {"esp32s3": "devkitc-s3-workload-demo", "esp32p4": "guition-p4-workload-demo"}[target]
    adaptive = configs[name]
    control = dict(adaptive)
    del control["resources"]
    pairs = [resolve_request(boards, modules, presets, q, target) for q in (control, adaptive)]
    (a, first), (b, second) = pairs
    require(a == b and first["selected"] == second["selected"] and
            first["fingerprint"] != second["fingerprint"] and
            compatibility_id(first) == compatibility_id(second), "invalid service comparison")
    if rebuild:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "control.json"
            path.write_text(json.dumps(control), encoding="utf-8")
            for args in (["--profile", str(path)], ["--configuration", name]):
                subprocess.run([sys.executable, "tools/build.py", *args], cwd=ROOT,
                               stdout=sys.stderr, check=True)
    base, current = [measure(*pair) for pair in pairs]
    delta = {k: current[k] - base[k] for k in base}
    return {"target": target, "control": base, "adaptive": current, "added_bytes": delta}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", choices=sorted(TARGETS), help="verify existing service pair")
    parser.add_argument("--build", action="store_true", help="compile the pair before verification")
    args = parser.parse_args()
    if args.build and not args.native:
        parser.error("--build requires --native")
    print(json.dumps(compare(args.native, args.build) if args.native else regression(), sort_keys=True))
