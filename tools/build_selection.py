"""Resolve firmware composition on the build host, before ESP-IDF."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

from tools.board_profiles import (
    ROOT, TARGETS, ProfileError, exact_keys, generate as generate_board,
    load_registry, read_json, require, resolve as resolve_board, slug,
    write_if_changed,
)

from tools.resource_config import generated_resources, validate_resources

MODES = {"board-specific", "generic-configurable"}
HARDWARE = {"native-radio", "verified-routing", "psram", "companion-radio"}
COMPONENT = re.compile(r"eg_[a-z][a-z0-9_]{0,62}", re.ASCII)
SYMBOL = re.compile(r"[A-Za-z_][A-Za-z0-9_]{0,127}", re.ASCII)
MODULE_KEYS = {"schema_version", "id", "kind", "component", "targets",
               "modes", "requires", "conflicts", "hardware", "link_symbols"}
BINDING_KINDS = {"gpio", "i2c", "spi", "uart", "sdmmc"}
PRESET_KEYS = {"schema_version", "id", "features", "drivers"}


def validate_list(value, check, label, nonempty=False):
    require(isinstance(value, list) and (not nonempty or bool(value)) and
            all(check(item) for item in value), f"{label}: invalid list")
    require(len(set(value)) == len(value), f"{label}: duplicate entry")


def valid_member(value, allowed):
    return isinstance(value, str) and value in allowed


def validate_module(module, kind, root):
    exact_keys(module, MODULE_KEYS | ({"binding_kinds"} if isinstance(module, dict) and
                "binding_kinds" in module else set()), "module")
    require(type(module["schema_version"]) is int and module["schema_version"] == 1,
            "unsupported module schema")
    require(slug(module["id"]), "invalid module id")
    require(module["kind"] == kind, "module kind does not match registry directory")
    name = module["component"]
    require(isinstance(name, str) and COMPONENT.fullmatch(name),
            "invalid ESPGeneric component name")
    require(name not in {"eg_board", "eg_platform", "eg_system", "eg_events", "eg_lifecycle", "eg_resources", "eg_driver", "eg_memory", "eg_capabilities", "eg_config"}, "core component cannot be optional")
    require(any((root / folder / name / "CMakeLists.txt").is_file()
                for folder in ("components", "optional_components")),
            f"missing implementation component: {name}")
    validate_list(module["targets"], lambda x: valid_member(x, TARGETS), "targets", True)
    validate_list(module["modes"], lambda x: valid_member(x, MODES), "modes", True)
    validate_list(module["requires"], slug, "requires")
    validate_list(module["conflicts"], slug, "conflicts")
    validate_list(module["hardware"], lambda x: valid_member(x, HARDWARE), "hardware")
    if "binding_kinds" in module:
        require(kind == "driver", "only drivers may declare physical binding kinds")
        validate_list(module["binding_kinds"], lambda x: valid_member(x, BINDING_KINDS),
                      "binding kinds", True)
    validate_list(module["link_symbols"],
                  lambda x: isinstance(x, str) and SYMBOL.fullmatch(x), "link symbols")
    require(module["id"] not in module["requires"] + module["conflicts"],
            "self dependency/conflict")
    require(not set(module["requires"]) & set(module["conflicts"]),
            "dependency also conflicts")
    return module


def macro_name(ident):
    return "EG_BUILD_HAS_" + ident.upper().replace("-", "_")


def validate_catalog(modules):
    components, symbols, macros = set(), set(), set()
    for ident, module in modules.items():
        require(module["component"] not in components, "duplicate component mapping")
        components.add(module["component"])
        macro = macro_name(ident)
        require(macro not in macros, "duplicate build macro")
        macros.add(macro)
        for symbol in module["link_symbols"]:
            require(symbol not in symbols, "duplicate link symbol")
            symbols.add(symbol)
        for reference in module["requires"] + module["conflicts"]:
            require(reference in modules, f"{ident}: unknown module {reference}")
    visited, active = set(), set()

    def visit(ident):
        require(ident not in active, f"circular dependency at {ident}")
        if ident in visited:
            return
        active.add(ident)
        for dep in modules[ident]["requires"]:
            visit(dep)
        active.remove(ident)
        visited.add(ident)

    for ident in sorted(modules):
        visit(ident)


def load_modules(root=ROOT):
    result = {}
    for directory, kind in (("features", "feature"), ("drivers", "driver")):
        for path in sorted((root / directory).rglob("manifest.json")):
            try:
                module = validate_module(read_json(path), kind, root)
                require(module["id"] not in result, "duplicate module id")
                result[module["id"]] = module
            except (ValueError, OSError) as error:
                raise ProfileError(f"{path}: {error}") from error
    validate_catalog(result)
    return result


def validate_preset(preset, modules):
    exact_keys(preset, PRESET_KEYS, "preset")
    require(type(preset["schema_version"]) is int and preset["schema_version"] == 1,
            "unsupported preset schema")
    require(slug(preset["id"]), "invalid preset id")
    for field, kind in (("features", "feature"), ("drivers", "driver")):
        validate_list(preset[field], slug, field)
        for ident in preset[field]:
            require(ident in modules and modules[ident]["kind"] == kind,
                    f"preset references unknown {kind}: {ident}")
    return preset


def load_presets(modules, root=ROOT):
    result = {}
    for path in sorted((root / "profiles" / "presets").glob("*.json")):
        try:
            preset = validate_preset(read_json(path), modules)
            require(preset["id"] not in result, "duplicate preset id")
            result[preset["id"]] = preset
        except (ValueError, OSError) as error:
            raise ProfileError(f"{path}: {error}") from error
    require("minimal" in result and not result["minimal"]["features"] and
            not result["minimal"]["drivers"], "minimal preset must be empty")
    return result


def resolve(modules, presets, board, mode="board-specific", preset="minimal",
            features=(), drivers=(), excludes=(), *, resources=None):
    require(mode in MODES, f"unknown build mode: {mode}")
    require(preset in presets, f"unknown preset: {preset}")
    features, drivers, excludes = list(features), list(drivers), list(excludes)
    for values, kind in ((features, "feature"), (drivers, "driver")):
        validate_list(values, slug, kind)
        for ident in values:
            require(ident in modules and modules[ident]["kind"] == kind,
                    f"unknown {kind}: {ident}")
    validate_list(excludes, slug, "exclusions")
    for ident in excludes:
        require(ident in modules, f"unknown excluded module: {ident}")
    for device in board.get("devices", []):
        ident = device["driver"]
        require(ident in modules and modules[ident]["kind"] == "driver",
                f"unknown board device driver: {ident}")
        require(board["target"] in modules[ident]["targets"],
                f"board device driver {ident} does not support {board['target']}")
        require(device["kind"] in modules[ident].get("binding_kinds", []),
                f"board device driver {ident} does not support {device['kind']} bindings")
    backlights = [d for d in board.get("devices", []) if d["driver"] == "backlight-pwm"]
    for d in backlights:
        require(d["id"] == "backlight" and d["kind"] == "gpio" and d["direction"] == "output" and
                d["initial"] == int(d["active_low"]) and d["pull"] == "none",
                "backlight requires an exclusive GPIO output, initial physical OFF")
    mandatory = set(board["required_drivers"])
    for ident in mandatory:
        require(ident in modules and modules[ident]["kind"] == "driver",
                f"unknown mandatory board driver: {ident}")
    excluded = set(excludes)
    explicit = set(features + drivers)
    require(not mandatory & excluded, "cannot exclude a mandatory board driver")
    require(not explicit & excluded, "explicit selection is also excluded")
    roots = mandatory | explicit | ((set(presets[preset]["features"]) |
                                    set(presets[preset]["drivers"])) - excluded)
    available = set()
    if board.get("companion"):
        available.add("companion-radio")
    if board["native_radio"]:
        available.add("native-radio")
    if board["routing_verified"]:
        available.add("verified-routing")
    if board["memory"]["psram_mb"]:
        available.add("psram")
    done, active, order = set(), set(), []

    def include(ident):
        require(ident not in active, f"circular dependency at {ident}")
        if ident in done:
            return
        require(ident not in excluded, f"required module excluded: {ident}")
        require(ident in modules, f"missing dependency: {ident}")
        module = modules[ident]
        require(board["target"] in module["targets"],
                f"{ident} does not support {board['target']}")
        require(mode in module["modes"], f"{ident} does not support {mode}")
        missing = set(module["hardware"]) - available
        require(not missing, f"{ident} requires hardware: {', '.join(sorted(missing))}")
        active.add(ident)
        for dep in sorted(module["requires"]):
            include(dep)
        active.remove(ident)
        done.add(ident)
        order.append(ident)

    for ident in sorted(roots):
        include(ident)
    if "firmware-update" in done:
        require("ota-single" in done or {"ota-https", "ota-activation"} <= done,
                "firmware-update requires ota-single or ota-https plus ota-activation")
    if "firmware-recovery-https" in done:
        from tools.ota_profile import recovery_network_binding
        recovery_network_binding(board, done)
    if "firmware-sd" in done:
        from tools.ota_profile import firmware_sd_device
        firmware_sd_device(board, done)
    # The runtime registry is deliberately fixed at two volumes.
    if {"storage-sdmmc", "wifi-hosted"} <= done:
        slots = [i["id"] for i in board.get("interfaces", [])
                 if i["kind"] == "sdmmc" and i["instance"] == 0]
        require(board.get("companion") == "esp32c6-sdio-slot1" and board["routing_verified"]
                and len(slots) == 1 and any(d["driver"] == "storage-sdmmc" and
                d["interface"] == slots[0] for d in board.get("devices", [])),
                "shared SDMMC requires verified P4 slot 0 storage and slot 1 C6")
    require(len(done & {"storage-flash", "storage-sdspi", "storage-sdmmc"}) <= 2,
            "at most two concrete storage providers may be selected")
    eth = board.get("ethernet")
    if eth:
        require(not ("ethernet-native" in done and eth["kind"] != "ip101-rmii") and
                not ("ethernet-spi" in done and eth["kind"] != "w5500-spi"),
                "selected Ethernet driver does not match board binding")
    for driver, binding in (("lcd-rgb","lcd_rgb"),("lcd-dsi","lcd_dsi")):
        if driver in done and binding in board:
            t = board[binding]["timing"]
            require(board["memory"]["psram_mb"]*1024*1024 >= t["width"]*t["height"]*2+256*1024,
                    "selected PSRAM variant cannot fit scanout memory and reserve")
    touch = board.get("touch")
    if touch and done & {"touch-capacitive","touch-xpt2046"}:
        require(("touch-xpt2046" in done) == (touch["controller"] == "xpt2046"),
                "selected touch driver does not match board binding")
        for driver, geometry in (
            ("lcd-spi", board.get("lcd_spi")),
            ("lcd-rgb", board.get("lcd_rgb", {}).get("timing")),
            ("lcd-dsi", board.get("lcd_dsi", {}).get("timing")),
            ("oled-ssd1306", {"width":128,"height":64} if any(d["driver"]=="oled-ssd1306" for d in board.get("devices",[])) else None)):
            if driver in done and geometry:
                require((touch["width"],touch["height"]) == (geometry["width"],geometry["height"]),
                        "touch logical geometry must match selected display")
    for ident in order:
        overlap = set(modules[ident]["conflicts"]) & done
        require(not overlap, f"{ident} conflicts with {', '.join(sorted(overlap))}")
    selection = {
        "schema_version": 1, "board_fingerprint": board["fingerprint"],
        "board": board["id"], "target": board["target"], "variant": board["memory"]["id"],
        "mode": mode, "preset": preset, "requested_features": sorted(features),
        "requested_drivers": sorted(drivers), "excluded": sorted(excludes),
        "mandatory_drivers": sorted(mandatory), "selected": order,
        "modules": [modules[ident] for ident in order],
    }
    if resources is not None:
        validate_resources(resources, order, board)
        if resources:
            selection["resources"] = resources
    if resources and "flash" in resources:
        from tools.flash_layout import plan
        selection["layout"] = plan(board["memory"]["flash_mb"], order, resources["flash"])
    if resources and "psram" in resources:
        rules = [rule for name, rule in resources["psram"].items() if name != "reserve_bytes"]
        if (board["memory"]["psram_mb"] and
                not any("psram" in m["hardware"] for m in selection["modules"]) and
                not any(r.get("mandatory") or any(m.get("mandatory") for m in r.get("members", {}).values())
                        for r in rules)):
            selection["optional_psram"] = True
    canonical = json.dumps(selection, sort_keys=True, separators=(",", ":"))
    selection["fingerprint"] = hashlib.sha256(canonical.encode()).hexdigest()
    return selection


# Explicit sleep is opt-in by composition; unknown future modules fail closed.
POWER_SLEEP_MODULES = frozenset({
    "power", "tool-runtime", "peripheral-manager", "management", "management-config", "management-api", "management-auth", "management-http", "management-https", "web-panel", "management-tools", "management-storage", "system-info", "system-diagnostics", "system-time", "battery", "battery-adc", "connectivity", "network", "storage", "wifi-native", "wifi-hotspot",
    "wifi-hosted", "ble-native", "ethernet-native", "ethernet-spi",
    "storage-flash", "storage-sdspi", "storage-sdmmc", "gpio", "i2c", "spi", "uart",
})


def power_sleep_supported(selected):
    allowed = POWER_SLEEP_MODULES
    if "management-tools" in selected:
        # Reviewed reference tools and add-on preference metadata only.
        # Existing tool runtime and storage guards still block live sessions.
        allowed |= {"reference-tools", "addon-manager"}
    if "peripheral-power" in selected:
        # Only reviewed providers whose close releases or quarantines every
        # hardware claim. Active sessions always block the runtime guard.
        allowed |= {"peripheral-power", "peripheral-diagnostics", "peripheral-tools",
                    "reference-tools", "addon-manager", "adc-native", "pwm-native", "pulse-native",
                    "sensor-sht31", "sensor-bme280", "sensor-bh1750", "sensor-lis3dh", "sensor-mpu6050",
                    "sensor-ina219", "gpio-mcp23017", "onewire-native", "sensor-ds18b20",
                    "rtc-ds3231", "gnss-nmea"}
    if "presentation-power" in selected:
        # Only stopped, explicitly coordinated providers. No input polling
        # or PSRAM scanout backend admitted by this composition policy.
        allowed |= {"presentation-power", "display", "touch", "backlight-pwm",
                    "lcd-spi", "oled-ssd1306", "touch-capacitive", "touch-xpt2046",
                    "render-basic", "ui-manager"}
    if "ota-activation" in selected:
        allowed |= {"ota", "ota-activation", "ota-stream", "ota-local", "ota-https", "ota-management"}
    if "automation-dispatch" in selected:
        allowed |= {"automation", "automation-persistence", "automation-dispatch"}
    return "power" in selected and set(selected) <= allowed


def generate(selection, out):
    out.mkdir(parents=True, exist_ok=True)
    stamp = out / "selection.json"
    if stamp.exists():
        require(read_json(stamp) == selection,
                "build directory belongs to another feature configuration; use a new -B directory")
    elif (out.parent.parent / "sdkconfig").exists():
        raise ProfileError("existing SDK configuration has no composition identity; use a fresh -B directory")
    components = [m["component"] for m in selection["modules"]]
    header = ["#pragma once", "/* Host-resolved compile-time feature flags. */"]
    header += [f"#define {macro_name(ident)} 1" for ident in selection["selected"]]
    if {"ota", "ota-single"} & set(selection["selected"]):
        from tools.ota_profile import compatibility_id
        header += [f'#define EG_OTA_COMPATIBILITY_ID "{compatibility_id(selection)}"']
    resources = selection.get("resources", {})
    if selection.get("optional_psram"):
        header.append("#define EG_MEMORY_OPTIONAL_PSRAM 1")
        write_if_changed(out / "sdkconfig.optional-psram", "CONFIG_SPIRAM_IGNORE_NOTFOUND=y\n")
    if {"internal", "psram"} & resources.keys():
        for pool in ("internal", "psram"):
            settings = resources.get(pool, {})
            count = sum(1 + len(v.get("members", {})) for k, v in settings.items() if k != "reserve_bytes")
            header += [f"#define EG_MEMORY_{pool.upper()}_ROWS {count}",
                       f"#define EG_MEMORY_{pool.upper()}_RESERVE {settings.get('reserve_bytes', 0)}u"]
    write_if_changed(out / "eg_features_generated.h", "\n".join(header) + "\n")
    runtime = {k: v for k, v in resources.items() if k not in ("flash", "cpu", "pressure")}
    if runtime:
        write_if_changed(out / "eg_budget_generated.c", generated_resources(runtime))
    from tools.resource_config import adaptive_defines
    definitions = adaptive_defines(resources)
    layout = selection.get("layout", {})
    if "config" in layout:
        from tools.flash_layout import generate as generate_layout
        definitions.extend(generate_layout(layout, out))
    write_if_changed(out / "eg_adaptive_generated.h", "#pragma once\n" + "\n".join(definitions) + "\n")
    write_if_changed(out / "selection.cmake",
                     'set(EG_HAS_BUDGETS ' + ('ON' if runtime else 'OFF') + ')\n'
                     + 'set(EG_PLANNED_LAYOUT ' + ('ON' if "config" in layout else 'OFF') + ')\n'
                     + 'set(EG_ADAPTIVE ' + ('ON' if definitions else 'OFF') + ')\n'
                     + 'set(EG_OPTIONAL_PSRAM ' + ('ON' if selection.get("optional_psram") else 'OFF') + ')\n'
                     + 'set(EG_SELECTED_COMPONENTS "' + ";".join(components) + '")\n'
                     + 'set(EG_POWER_COORDINATED_SLEEP '
                     + ('ON' if power_sleep_supported(selection["selected"]) else 'OFF') + ')\n')
    write_if_changed(stamp, json.dumps(selection, indent=2, sort_keys=True) + "\n")


def csv(value):
    return value.split(",") if value else []


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", default="")
    parser.add_argument("--variant", default="")
    parser.add_argument("--target", default="")
    parser.add_argument("--mode", default="board-specific")
    parser.add_argument("--preset", default="minimal")
    parser.add_argument("--features", default="")
    parser.add_argument("--drivers", default="")
    parser.add_argument("--exclude", default="")
    parser.add_argument("--resource-profile", default="")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args(argv)
    try:
        modules = load_modules()
        presets = load_presets(modules)
        if args.list:
            for ident, module in modules.items():
                print(f"{module['kind']}: {ident}")
            print("presets: " + ", ".join(sorted(presets)))
            return 0
        require(args.out is not None, "--out required for generation")
        boards = load_registry()
        board = resolve_board(boards, args.board, args.variant, args.target)
        resources = None
        if args.resource_profile:
            profile = read_json(Path(args.resource_profile))
            require(isinstance(profile, dict) and "resources" in profile, "missing resource settings")
            resources = profile["resources"]
        selection = resolve(modules, presets, board, args.mode, args.preset,
                            csv(args.features), csv(args.drivers), csv(args.exclude), resources=resources)
        if args.resource_profile:
            from tools.build import resolve_request
            require(resolve_request(boards, modules, presets, profile) == (board, selection),
                    "firmware resource profile does not match native selection")
        out = args.out
        for directory, expected in ((out / "board", board),
                                    (out / "composition", selection)):
            stamp = directory / "selection.json"
            if stamp.exists():
                require(read_json(stamp) == expected,
                        "build directory identity changed; use a new -B directory")
            elif (out.parent / "sdkconfig").exists():
                raise ProfileError("existing SDK configuration has no selection identity; use a fresh -B directory")
        generate_board(board, out / "board")
        generate(selection, out / "composition")
        print(f"Selected {board['id']} / {board['memory']['id']} ({board['target']}); "
              f"{args.mode}, modules: {', '.join(selection['selected']) or 'none'}")
        return 0
    except (ValueError, OSError) as error:
        print(f"Build selection failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
