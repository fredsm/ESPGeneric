"""Stage 0 CI: independent artifact/flash checks and pinned SDK size budgets."""
import argparse
import json
from pathlib import Path
import re
import sys

from tools.board_profiles import ROOT, read_json, require
from tools.build import REQUIRED_ARTIFACTS, SDK_VERSION, sha256_file

METRICS = {"image", "bin", "diram"}


def parse_size_report(text):
    # Pinned IDF v5.5.2 size output; reject absent or ambiguous measurements.
    text = re.sub(r"\x1b\[[0-?]*[ -/]*[@-~]", "", text)
    images = re.findall(r"^\s*Total image size:\s*([\d,]+)\s+bytes", text, re.M)
    diram = re.findall(r"^\s*[│|]\s*DIRAM\s*[│|]\s*([\d,]+)\s*[│|]", text, re.M)
    require(len(images) == len(diram) == 1, "missing or ambiguous native size measurements")
    result = {"image": int(images[0].replace(",", "")), "diram": int(diram[0].replace(",", ""))}
    require(all(value > 0 for value in result.values()), "invalid native size measurements")
    return result


def verify_artifacts(build, board, selection):
    manifest = read_json(build / "artifacts.json")
    require(isinstance(manifest, dict) and manifest.get("schema_version") == 1 and manifest.get("sdk") == SDK_VERSION,
            "unexpected artifact manifest schema or SDK")
    require((manifest.get("board"), manifest.get("variant"), manifest.get("target"),
             manifest.get("composition_fingerprint")) ==
            (board["id"], board["memory"]["id"], board["target"], selection["fingerprint"]),
            "artifact manifest has wrong build identity")
    artifacts = manifest.get("artifacts")
    require(isinstance(artifacts, list), "invalid artifact list")
    seen = set()
    for artifact in artifacts:
        require(isinstance(artifact, dict), "invalid artifact entry")
        relative = artifact.get("path")
        require(isinstance(relative, str) and relative in REQUIRED_ARTIFACTS and relative not in seen,
                "unexpected or duplicate artifact path")
        seen.add(relative)
        path = build / relative
        require(path.is_file() and path.resolve() == path and path.stat().st_size > 0,
                f"invalid artifact path: {relative}")
        require(type(artifact.get("bytes")) is int and path.stat().st_size == artifact["bytes"] and
                artifact.get("sha256") == sha256_file(path),
                f"artifact size or digest mismatch: {relative}")
    require(seen == set(REQUIRED_ARTIFACTS), "missing required artifact")


def verify_flash_args(build, board):
    args = read_json(build / "flasher_args.json")
    expected = {
        0 if board["target"] == "esp32s3" else 0x2000: "bootloader/bootloader.bin",
        0x8000: "partition_table/partition-table.bin",
        0x10000: "espgeneric.bin",
    }
    require(isinstance(args, dict), "invalid flash arguments")
    files = args.get("flash_files")
    require(isinstance(files, dict), "missing flash file map")
    actual = {}
    for address, name in files.items():
        offset = int(address, 0)
        require(offset not in actual, "duplicate flash offset")
        actual[offset] = name
    require(actual == expected, "unexpected flash map (must not write an NVS image)")
    settings = args.get("flash_settings")
    require(isinstance(settings, dict) and settings.get("flash_mode") == "dio" and
            settings.get("flash_size") == f"{board['memory']['flash_mb']}MB",
            "flash mode or size differs from board profile")
    extra = args.get("extra_esptool_args")
    require(isinstance(extra, dict) and extra.get("chip") == board["target"], "flash chip mismatch")


def evaluate_budget(budgets, board, selection, case, actual):
    require(budgets.get("schema_version") == 1 and budgets.get("sdk") == SDK_VERSION,
            "invalid size budget catalog")
    key = f"{board['target']}/{case}"
    entry = budgets["cases"].get(key)
    require(entry is not None, f"missing explicit size budget: {key}")
    require(entry.get("board", "generic-" + board["target"]) == board["id"],
            "budget does not match board identity")
    require(entry["variant"] == board["memory"]["id"] and entry["mode"] == selection["mode"] and
            entry["selected"] == sorted(selection["selected"]), "budget does not match composition")
    require(set(actual) == METRICS and set(entry["baseline"]) == METRICS and
            set(entry["limit"]) == METRICS, "invalid budget metrics")
    for key_ in METRICS:
        require(all(type(v) is int and v > 0 for v in
                    (actual[key_], entry["baseline"][key_], entry["limit"][key_])) and
                entry["baseline"][key_] <= entry["limit"][key_], "invalid budget values")
    # Preserve earlier gates; closure stages additionally fence measured growth.
    limit = dict(entry["limit"])
    for name in ("stage6_final_reference", "stage7_final_reference", "stage8_final_reference"):
        ref = budgets.get(name, {})
        measured = ref.get("measurements", {}).get(key)
        if measured is None:
            continue
        growth = ref["growth"]
        require(set(measured) == METRICS and set(growth) == METRICS, "invalid closure metrics")
        for metric in METRICS:
            require(type(measured[metric]) is int and 0 < measured[metric] <= limit[metric] and
                    type(growth[metric]) is int and growth[metric] >= 0, "invalid closure budget")
            limit[metric] = min(limit[metric], measured[metric] + growth[metric])
    return {
        "schema_version": 1, "case": key, "sdk": SDK_VERSION,
        "reference_commit": entry.get("reference_commit", budgets["reference_commit"]),
        "actual": actual, "baseline": entry["baseline"], "limit": limit,
        "passed": all(actual[k] <= limit[k] for k in METRICS)
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--case", required=True, choices=("minimal", "configurable", "preset", "gpio", "i2c", "spi", "uart", "reference-minimal", "reference-integrated", "reference-psram", "storage", "storage-flash", "storage-sdspi", "storage-combined", "storage-sdmmc", "storage-flash-sdmmc", "storage-dual-sd", "storage-console", "connectivity", "network", "wifi-native", "wifi-hotspot", "ethernet-native", "ethernet-spi", "wifi-ethernet", "wifi-hosted", "hosted-ethernet", "ble-native", "wifi-ble", "connectivity-console", "connectivity-full", "power", "power-wifi", "power-ethernet", "power-storage", "power-battery", "battery-policy", "reference-power", "power-console", "power-psram", "display", "touch", "input", "presentation", "presentation-power", "lcd-spi", "lcd-qspi-fixture", "render-basic", "oled-fixture", "rgb-fixture", "dsi-fixture", "touch-cap-fixture", "touch-spi-fixture", "touch-display-fixture", "input-gpio-fixture", "input-combined-fixture", "presentation-coordinated", "presentation-pwm-fixture", "presentation-full-fixture", "tool-runtime", "tool-services", "tool-console", "ui-manager", "ui-manager-fixture", "ui-input", "ui-input-fixture", "ui-render", "ui-render-fixture", "ui-render-scanout", "reference-tools", "reference-console", "reference-ui", "stage6-headless-complete", "stage6-ui-complete", "peripheral-manager", "peripheral-services", "native-peripherals", "native-peripheral-coexist", "environmental-sensors", "motion-sensors", "electrical-peripherals", "rtc-gnss", "peripheral-tools", "peripheral-status-only", "peripheral-tools-coexist", "management", "management-services", "system-services", "system-services-coexist", "system-time-sources", "system-time-network", "management-config", "management-config-coexist", "management-local", "management-api", "management-auth", "management-auth-coexist", "management-http", "management-https", "management-https-coexist", "web-panel", "web-panel-coexist", "web-panel-console", "management-tools", "management-storage", "remote-management", "stage8-local-complete", "stage8-network-panel"))
    args = parser.parse_args()
    try:
        build = args.build.resolve()
        board = read_json(build / "generated/board/selection.json")
        selection = read_json(build / "generated/composition/selection.json")
        verify_artifacts(build, board, selection)
        verify_flash_args(build, board)
        actual = parse_size_report((build / "size.txt").read_text(encoding="utf-8"))
        actual["bin"] = (build / "espgeneric.bin").stat().st_size
        report = evaluate_budget(read_json(ROOT / "profiles/stage-0-budgets.json"),
                                 board, selection, args.case, actual)
        for metric in sorted(METRICS):
            print(f"{metric}: {actual[metric]} bytes; baseline {report['baseline'][metric]}; "
                  f"limit {report['limit'][metric]}")
        path = build / "budget-report.json"
        require(not path.is_symlink(), "invalid budget report path")
        path.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        require(report["passed"], "Stage 0 size budget exceeded; review growth before adjusting limits")
        print("Verified artifact digests, flash map and Stage 0 size budgets")
        return 0
    except (ValueError, OSError, KeyError, TypeError) as error:
        print(f"Stage 0 verification failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
