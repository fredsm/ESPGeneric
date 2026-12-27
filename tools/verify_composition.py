"""Inspect the actual ESP-IDF component list and ELF symbols (CI host only)."""
import argparse
from pathlib import Path
import subprocess
import struct
import sys

from tools.board_profiles import read_json, require
from tools.build_selection import load_modules, csv


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--expect", default="")
    parser.add_argument("--mode", required=True)
    args = parser.parse_args()
    try:
        modules = load_modules()
        board = read_json(args.build / "generated/board/selection.json")
        selection = read_json(args.build / "generated/composition/selection.json")
        project = read_json(args.build / "project_description.json")
        expected = set(csv(args.expect))
        require(set(selection["selected"]) == expected, "unexpected resolved module selection")
        require(selection["mode"] == args.mode, "unexpected build mode")
        require(project["target"] == board["target"] == selection["target"], "target mismatch")
        require(board["fingerprint"] == selection["board_fingerprint"], "board identity mismatch")
        built = set(project["build_components"])
        require({"eg_board", "eg_platform", "eg_system", "eg_lifecycle", "eg_events",
                 "eg_resources", "eg_driver", "eg_memory", "eg_capabilities", "eg_config", "nvs_flash"} <= built,
                "missing core components")
        table = (args.build / "partition_table/partition-table.bin").read_bytes()
        entries = {}
        for start in range(0, len(table) - 31, 32):
            magic, typ, subtype, offset, size, label, flags = struct.unpack_from("<HBBII16sI", table, start)
            if magic != 0x50AA:
                break
            name = label.rstrip(b"\x00").decode("ascii")
            require(name not in entries, "duplicate partition label")
            entries[name] = (typ, subtype, offset, size, flags)
        require(entries.get("nvs") == (1, 2, 0x9000, 0x6000, 0),
                "default NVS layout changed")
        require(entries.get("phy_init") == (1, 1, 0xf000, 0x1000, 0),
                "PHY layout changed")
        require(set(entries) == {"nvs", "phy_init", "factory", "eg_config"},
                "unexpected stage 0 partition layout")
        require(entries.get("factory") == (0, 0, 0x10000, 0x100000, 0),
                "factory layout changed")
        require(entries.get("eg_config") == (1, 2, 0x110000, 0x3000, 0),
                "core settings partition missing or unexpected")
        declared = {m["component"] for m in modules.values()}
        selected_components = {modules[ident]["component"] for ident in expected}
        require(built & declared == selected_components, "unexpected optional ESP-IDF components")
        # Stage 2A–2C provides lifecycle metadata only, never a native
        # filesystem or SD provider, even when the storage feature is selected.
        require(not (built & {"fatfs", "spiffs", "wear_levelling", "sdmmc",
                              "esp_driver_sdspi", "esp_driver_sdmmc"}),
                "unexpected native storage dependency")
        require(("esp_psram" in built) == bool(board["memory"]["psram_mb"]),
                "unexpected PSRAM component inclusion")
        compiler = Path(project["c_compiler"])
        require(compiler.name.endswith("gcc"), "unexpected compiler name")
        nm = compiler.with_name(compiler.name[:-3] + "nm")
        output = subprocess.run([str(nm), "-g", "--defined-only",
                                 str(args.build / "espgeneric.elf")],
                                check=True, capture_output=True, text=True)
        symbols = {line.split()[-1] for line in output.stdout.splitlines() if line.split()}
        require({"eg_system_init", "eg_lifecycle_boot", "eg_events_dispatch",
                 "eg_resources_init", "eg_memory_snapshot", "eg_capabilities_init",
                 "eg_config_load"} <= symbols,
                "missing linked core symbols")
        for ident, module in modules.items():
            for symbol in module["link_symbols"]:
                require((symbol in symbols) == (ident in expected),
                        f"unexpected ELF symbol state: {symbol}")
        print(f"Verified {args.mode}: {', '.join(sorted(expected)) or 'no optional components'}")
        return 0
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        print(f"Composition verification failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
