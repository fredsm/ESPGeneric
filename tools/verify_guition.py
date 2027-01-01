"""Verify Guition build products offline. No device or deployment operations."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys

from tools.board_profiles import ROOT, EARLY_GUITION, load_registry, read_json, require
from tools.build import (SDK_VERSION, build_relative, check_completed_identity, load_configurations,
                         resolve_request, safe_build_path, sha256_file)
from tools.build_selection import load_presets
from tools.ci_matrix import load_cases
from tools.verify_stage0 import evaluate_budget, parse_size_report, verify_artifacts, verify_flash_args

BOARD = "guition-jc4880p443c-i-w-y"
CASES = {
    "guition-bringup-rev0-1": "f16r0-rev0-1",
    "guition-bringup-rev3": "f16r0-rev3",
    "guition-psram-rev3": "f16r32-hex-rev3",
    "guition-services-rev3": "f16r32-hex-rev3",
}


def revisions(case):
    return (1, 199) if CASES[case] == "f16r0-rev0-1" else (300, 399)


def check_header(header, case):
    # ESP-IDF esp_image_header_t, little endian. DIO, 16 MiB, 80 MHz.
    require(len(header) == 24 and header[0] == 0xe9 and header[2:4] == bytes((2, 0x4f)),
            "invalid P4 image header or flash parameters")
    require(struct.unpack_from("<H", header, 12)[0] == 18 and
            struct.unpack_from("<HH", header, 15) == revisions(case),
            "P4 image targets the wrong chip or revision range")


def check_image(image, case, elf_sha256=None):
    check_header(image[:24], case)
    require(len(image) >= 24 + 8 + 32 and image[23] == 1 and
            hashlib.sha256(image[:-32]).digest() == image[-32:], "invalid appended image digest")
    if elf_sha256 is not None:
        # First segment contains esp_app_desc_t after the 24 + 8 byte headers.
        require(image[32:36] == bytes.fromhex("3254cdab") and image[176:208].hex() == elf_sha256,
                "application descriptor does not match the linked ELF")


def check_sdk(text, case):
    low, high = revisions(case)
    ram = CASES[case] == "f16r32-hex-rev3"
    ota = case == "guition-services-rev3"
    partition = "partitions.ota.csv" if ota else "partitions.csv"
    required = {'IDF_TARGET="esp32p4"', 'ESPTOOLPY_FLASHSIZE="16MB"', 'ESPTOOLPY_FLASHMODE="dio"',
                'ESP_CONSOLE_USB_SERIAL_JTAG=y', f'ESP32P4_REV_MIN_FULL={low}',
                f'ESP32P4_REV_MAX_FULL={high}', f'PARTITION_TABLE_CUSTOM_FILENAME="{partition}"'}
    if ram:
        required.update({"SPIRAM_MODE_HEX=y", "SPIRAM_BOOT_INIT=y", "SPIRAM_MEMTEST=y", "SPIRAM_SPEED_80M=y"})
    settings = {line[7:] for line in text.splitlines() if line.startswith("CONFIG_")}
    require(required <= settings, f"missing SDK settings: {sorted(required - settings)}")
    require(("SPIRAM=y" in settings) == ram and ("BOOTLOADER_APP_ROLLBACK_ENABLE=y" in settings) == ota
            and "ESP_CONSOLE_UART_DEFAULT=y" not in settings, "unexpected RAM, rollback or console settings")


def check_product(build, case, request, board, composition):
    expected = EARLY_GUITION if case == "guition-bringup-rev0-1" else BOARD
    require(board["id"] == expected and board["memory"]["id"] == CASES[case] and
            not board["routing_verified"] and not any(m["kind"] == "driver" for m in composition["modules"]),
            "unexpected board, routing or physical provider")
    check_completed_identity(build, board, composition)
    saved = read_json(build / "build-profile.json")
    # Named configurations have an ID. CI constructs the equivalent anonymous profile.
    require(saved == request or saved == {k: v for k, v in request.items() if k != "id"},
            "saved profile differs from the current named configuration")
    verify_artifacts(build, board, composition)
    verify_flash_args(build, board, ota=case == "guition-services-rev3")
    check_sdk((build / "sdkconfig").read_text(encoding="utf-8"), case)
    check_image((build / "espgeneric.bin").read_bytes(), case, sha256_file(build / "espgeneric.elf"))
    check_image((build / "bootloader/bootloader.bin").read_bytes(), case)


def verify_all(single=None):
    rows, modules = load_cases()
    cases = {r["case"]: r for r in rows if r["board"] in (EARLY_GUITION, BOARD)}
    require(cases.keys() == CASES.keys(), "unexpected Guition case catalog")
    boards, presets = load_registry(), load_presets(modules)
    configs = load_configurations(boards, modules, presets)
    budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
    reports = {}
    for case in ([single] if single else CASES):
        request = configs[case.replace("guition-", "guition-p4-")]
        board, selection = resolve_request(boards, modules, presets, request)
        build = safe_build_path(ROOT, build_relative(board, selection))
        check_product(build, case, request, board, selection)
        row = cases[case]
        subprocess.run([sys.executable, "-m", "tools.verify_composition", str(build),
                        "--mode", row["mode"], "--expect", row["expect"]], cwd=ROOT, check=True,
                       stdout=sys.stderr)
        # Recompute from this build instead of trusting a stale budget-report.json.
        size = subprocess.check_output([sys.executable, "-m", "esp_idf_size", "--ng", "--no-color",
                                        str(build / "espgeneric.map")],
                                       stderr=subprocess.STDOUT, env=dict(os.environ, PYTHONIOENCODING="utf-8"))
        actual = parse_size_report(size.decode("utf-8"))
        actual["bin"] = (build / "espgeneric.bin").stat().st_size
        report = evaluate_budget(budgets, board, selection, case, actual)
        require(report["passed"], f"{case} exceeded size budget: {report}")
        reports[case] = dict(actual=actual, limit=report["limit"], profile=request["id"],
                             manifest_sha256=sha256_file(build / "artifacts.json"),
                             partition_sha256=sha256_file(build / "partition_table/partition-table.bin"))
    return {"sdk": SDK_VERSION, "scope": "offline build verification only", "cases": reports}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--case", choices=CASES)
    args = parser.parse_args()
    try:
        print(json.dumps(verify_all(args.case), indent=2, sort_keys=True))
    except (ValueError, OSError, KeyError, TypeError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Guition verification failed: {exc}")
