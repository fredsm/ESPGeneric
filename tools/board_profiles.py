"""Board registry and CMake hook: v1 and compact v2 hardware bindings."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.board_bindings import V2_KEYS, validate_bindings, generate_bindings

ROOT = Path(__file__).resolve().parents[1]
SLUG = re.compile(r"[a-z][a-z0-9-]{0,62}", re.ASCII)
# Silicon GPIO numbering only, NOT a list of usable pins on an actual board.
TARGETS = {
    "esp32s3": {"pins": set(range(49)) - {22, 23, 24, 25}, "radio": True,
                "psram": {"none": {0}, "quad": {2}, "octal": {8}}},
    "esp32p4": {"pins": set(range(55)), "radio": False,
                "psram": {"none": {0}, "hex": {16, 32}}},
}
BOARD_KEYS = {"schema_version", "id", "name", "target", "routing_verified",
              "native_radio", "reserved_pins", "assignable_pins", "required_drivers", "init",
              "default_variant", "memory_variants"}
MEMORY_KEYS = {"id", "flash_mb", "flash_mode", "psram_mb", "psram_mode"}


class ProfileError(ValueError):
    pass


def require(condition, message):
    if not condition:
        raise ProfileError(message)


def slug(value):
    return isinstance(value, str) and SLUG.fullmatch(value) is not None


def exact_keys(value, keys, label):
    require(isinstance(value, dict) and set(value) == keys,
            f"{label}: missing or unknown fields")


def reject_duplicate_keys(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON key: {key}")
        result[key] = value
    return result


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"),
                      object_pairs_hook=reject_duplicate_keys)


def validate_board(board):
    require(isinstance(board, dict) and type(board.get("schema_version")) is int and
            board["schema_version"] in (1, 2), "unsupported board schema version")
    exact_keys(board, BOARD_KEYS | ((V2_KEYS | ({"ethernet", "companion", "battery_adc", "lcd_spi", "lcd_rgb", "lcd_dsi", "touch", "buttons", "encoder", "primary_console"} & set(board))) if board["schema_version"] == 2 else set()), "board")
    require(slug(board["id"]), "invalid board id")
    require(isinstance(board["name"], str) and 0 < len(board["name"]) <= 80,
            "invalid board name")
    target = board["target"]
    require(isinstance(target, str) and target in TARGETS, "unsupported target")
    caps = TARGETS[target]
    require(type(board["routing_verified"]) is bool, "invalid routing flag")
    if "primary_console" in board:
        require(target == "esp32p4" and not board["routing_verified"] and
                board["primary_console"] == "usb-serial-jtag",
                "USB Serial/JTAG console requires an unverified P4 bring-up profile")
    require(type(board["native_radio"]) is bool and
            (not board["native_radio"] or caps["radio"]), "invalid native radio")
    pins = board["reserved_pins"]
    require(isinstance(pins, list) and
            all(type(pin) is int and pin in caps["pins"] for pin in pins),
            "invalid reserved GPIO")
    require(len(set(pins)) == len(pins), "duplicate reserved GPIO")
    allowed = board["assignable_pins"]
    require(isinstance(allowed, list) and
            all(type(pin) is int and pin in caps["pins"] for pin in allowed),
            "invalid assignable GPIO")
    require(len(set(allowed)) == len(allowed), "duplicate assignable GPIO")
    require(not set(allowed) & set(pins), "assignable GPIO is reserved")
    require(board["routing_verified"] or not allowed, "unverified routing cannot allow GPIO assignment")
    drivers = board["required_drivers"]
    require(isinstance(drivers, list) and all(slug(driver) for driver in drivers),
            "invalid driver identifier")
    require(len(set(drivers)) == len(drivers), "duplicate required driver")
    require(board["init"] == "none", "unsupported board initialization hook")
    variants = board["memory_variants"]
    require(isinstance(variants, list) and len(variants) > 0, "no memory variants")
    ids = set()
    for variant in variants:
        revision_field = ({"p4_revision_family"} if board["schema_version"] == 2 and
                          isinstance(variant, dict) and "p4_revision_family" in variant else set())
        exact_keys(variant, MEMORY_KEYS | revision_field, "memory variant")
        if revision_field:
            require(target == "esp32p4" and variant["p4_revision_family"] in ("rev0-1", "rev3"),
                    "unsupported P4 silicon revision family")
        vid = variant["id"]
        require(slug(vid) and vid not in ids, "invalid or duplicate memory variant")
        ids.add(vid)
        require(type(variant["flash_mb"]) is int and variant["flash_mb"] in {4, 8, 16},
                "unsupported flash size")
        require(variant["flash_mode"] == "dio", "only DIO flash profiles are supported")
        mode = variant["psram_mode"]
        require(isinstance(mode, str) and mode in caps["psram"], "unsupported PSRAM mode")
        require(type(variant["psram_mb"]) is int and
                variant["psram_mb"] in caps["psram"][mode],
                "PSRAM capacity does not match target/mode")
    require(slug(board["default_variant"]) and board["default_variant"] in ids,
            "unknown default memory variant")
    if board["schema_version"] == 2:
        validate_bindings(board, require, exact_keys, slug)
    return board


def load_registry(directory=ROOT / "boards"):
    boards = {}
    for path in sorted(directory.rglob("board.json")):
        try:
            board = validate_board(read_json(path))
            require(board["id"] not in boards, "duplicate board id")
        except (ValueError, OSError) as error:
            raise ProfileError(f"{path}: {error}") from error
        boards[board["id"]] = board
    require(boards, "no board profiles available")
    return boards


def resolve(registry, board_id="", variant_id="", target=""):
    require(not target or target in TARGETS, "select esp32s3 or esp32p4")
    if not board_id:
        require(target, "select a board or IDF_TARGET")
        board_id = f"generic-{target}"
    require(board_id in registry, f"unknown board: {board_id}")
    board = registry[board_id]
    require(not target or target == board["target"], "board/processor target mismatch")
    variant_id = variant_id or board["default_variant"]
    variant = next((v for v in board["memory_variants"] if v["id"] == variant_id), None)
    require(variant is not None, f"unknown memory variant: {variant_id}")
    selected = {k: v for k, v in board.items() if k not in {"memory_variants", "default_variant"}}
    selected["memory"] = variant
    canonical = json.dumps(selected, sort_keys=True, separators=(",", ":"))
    selected["fingerprint"] = hashlib.sha256(canonical.encode()).hexdigest()
    return selected


def write_if_changed(path, value):
    if not path.exists() or path.read_text(encoding="utf-8") != value:
        path.write_text(value, encoding="utf-8", newline="\n")


def generate(selection, output):
    output.mkdir(parents=True, exist_ok=True)
    stamp = output / "selection.json"
    if stamp.exists():
        require(read_json(stamp) == selection,
                "build directory belongs to another board/memory configuration; use a new -B directory")
    elif (output.parent.parent / "sdkconfig").exists():
        raise ProfileError("existing SDK configuration has no board identity; use a fresh -B directory")
    memory = selection["memory"]
    target = selection["target"]
    board = selection["id"]
    variant = memory["id"]
    flash = memory["flash_mb"]
    psram = memory["psram_mb"]
    mode = memory["psram_mode"]
    mask = sum(1 << pin for pin in selection["reserved_pins"])
    allowed_mask = sum(1 << pin for pin in selection["assignable_pins"])
    sdk = [f"CONFIG_ESPTOOLPY_FLASHSIZE_{flash}MB=y", "CONFIG_ESPTOOLPY_FLASHMODE_DIO=y"]
    mode_symbols = {"quad": "QUAD", "octal": "OCT", "hex": "HEX"}
    checks = [f"#if !defined(CONFIG_IDF_TARGET_{target.upper()})",
              '#error "Board processor does not match SDK target"', "#endif",
              f"#if !defined(CONFIG_ESPTOOLPY_FLASHSIZE_{flash}MB) || !defined(CONFIG_ESPTOOLPY_FLASHMODE_DIO)",
              '#error "Flash configuration does not match the board profile"', "#endif"]
    # Explicit revision families are opt-in; legacy profiles keep identical SDK defaults.
    revision = memory.get("p4_revision_family")
    if revision:
        early = revision == "rev0-1"
        sdk += (["CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y", "CONFIG_ESP32P4_REV_MIN_1=y"] if early else
                ["# CONFIG_ESP32P4_SELECTS_REV_LESS_V3 is not set", "CONFIG_ESP32P4_REV_MIN_300=y"])
        min_rev, max_rev = (1, 199) if early else (300, 399)
        checks += [f"#if CONFIG_ESP32P4_REV_MIN_FULL != {min_rev} || CONFIG_ESP32P4_REV_MAX_FULL != {max_rev}",
                   '#error "P4 silicon revision family does not match the board variant"', "#endif"]
    if psram:
        symbol = mode_symbols[mode]
        speed = "80M" if mode == "hex" else "40M"
        sdk += ["CONFIG_SPIRAM=y", f"CONFIG_SPIRAM_MODE_{symbol}=y",
                f"CONFIG_SPIRAM_SPEED_{speed}=y", "CONFIG_SPIRAM_BOOT_INIT=y"]
        checks += [f"#if !defined(CONFIG_SPIRAM) || !defined(CONFIG_SPIRAM_MODE_{symbol}) || !defined(CONFIG_SPIRAM_BOOT_INIT) || !defined(CONFIG_SPIRAM_SPEED_{speed})",
                   '#error "PSRAM configuration does not match the board profile"', "#endif"]
    else:
        checks += ["#ifdef CONFIG_SPIRAM", '#error "PSRAM must be disabled for this memory variant"', "#endif"]
    if selection.get("primary_console") == "usb-serial-jtag":
        sdk += ["CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y"]
        checks += ["#if !defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG) || defined(CONFIG_ESP_CONSOLE_UART)",
                   '#error "Board requires USB Serial/JTAG as primary console"', "#endif"]
    elif selection["schema_version"] == 2 and selection["routing_verified"]:
        sdk += ["CONFIG_ESP_CONSOLE_UART_DEFAULT=y"]
        checks += ["#if !defined(CONFIG_ESP_CONSOLE_UART_DEFAULT)",
                   '#error "Verified v2 routing currently requires the default SDK UART console"', "#endif"]
    header = [
        "#pragma once", "#include <stdint.h>", '#include "sdkconfig.h"',
        f'#define EG_BOARD_ID "{board}"', f"#define EG_BOARD_SCHEMA_VERSION {selection['schema_version']}", f'#define EG_BOARD_VARIANT "{variant}"',
        f'#define EG_BOARD_TARGET "{target}"', f"#define EG_BOARD_FLASH_MB {flash}",
        f"#define EG_BOARD_PSRAM_MB {psram}", f'#define EG_BOARD_PSRAM_MODE "{mode}"',
        f"#define EG_BOARD_RESERVED_GPIO_MASK UINT64_C(0x{mask:x})",
        f"#define EG_BOARD_ASSIGNABLE_GPIO_MASK UINT64_C(0x{allowed_mask:x})",
        f"#define EG_BOARD_ROUTING_VERIFIED {int(selection['routing_verified'])}",
        f"#define EG_BOARD_NATIVE_RADIO {int(selection['native_radio'])}",
        f"#define EG_BOARD_HAS_COMPANION {int('companion' in selection)}",
    ] + checks
    cmake = [f'set(EG_RESOLVED_TARGET "{target}")',
             f'set(EG_RESOLVED_BOARD "{board}")',
             f'set(EG_RESOLVED_VARIANT "{variant}")',
             f'set(EG_ENABLE_PSRAM {"ON" if psram else "OFF"})']
    if any(i.get("io_ldo") == 4 for i in selection.get("interfaces", [])):
        cmake.append("set(EG_SDMMC_LDO4 ON)")
    write_if_changed(output / "sdkconfig.board", "\n".join(sdk) + "\n")
    write_if_changed(output / "eg_board_generated.h", "\n".join(header) + "\n")
    write_if_changed(output / "eg_board_bindings_generated.h", generate_bindings(selection))
    write_if_changed(output / "selection.cmake", "\n".join(cmake) + "\n")
    write_if_changed(stamp, json.dumps(selection, indent=2, sort_keys=True) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", default="")
    parser.add_argument("--variant", default="")
    parser.add_argument("--target", default="")
    parser.add_argument("--out", type=Path)
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args()
    try:
        registry = load_registry()
        if args.list:
            for board_id, board in registry.items():
                print(f"{board_id}: " + ", ".join(v["id"] for v in board["memory_variants"]))
            return 0
        require(args.out is not None, "--out required for generation")
        selected = resolve(registry, args.board, args.variant, args.target)
        generate(selected, args.out)
        print(f"Selected {selected['id']} / {selected['memory']['id']} ({selected['target']})")
        return 0
    except (ValueError, OSError) as error:
        print(f"Board selection failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
