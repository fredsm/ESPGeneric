"""Build/provision independent factory recovery; send an authenticated release pair.

Normal application versions are released with tools.ota_manifest, not native flash.
Only this tool may provision the factory recovery through the ordinary SDK flash action.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import time

from tools.board_profiles import ROOT, read_json, require
from tools.build import native_idf
from tools.ota_manifest import prefix, version_fields
from tools.ota_profile import compatibility_id, SINGLE_RECOVERY_BYTES, SINGLE_DATA_OFFSET
from tools.verify_stage0 import verify_artifacts, parse_size_report
from tools.verify_composition import verify_partitions


def inputs(build, allow_unprovisioned=False):
    board = read_json(build / "generated/board/selection.json")
    selection = read_json(build / "generated/composition/selection.json")
    verify_artifacts(build, board, selection)
    require("ota-single" in selection["selected"], "select ota-single in the main build")
    verify_partitions((build / "partition_table/partition-table.bin").read_bytes(),
                      False, board["memory"]["flash_mb"], single=True)
    config = (build / "sdkconfig").read_text(encoding="utf-8")
    keys = re.findall(r'^CONFIG_EG_SINGLE_TRUST_KEY_HEX="([0-9a-fA-F]*)"$', config, re.M)
    require(len(keys) == 1 and (re.fullmatch(r"04[0-9a-fA-F]{128}", keys[0]) or
                                (allow_unprovisioned and not keys[0])),
            "provision a P-256 public trust key before recovery build")
    image = (build / "espgeneric.bin").read_bytes()
    prefix(selection, image)
    version = version_fields(image[48:80].split(b"\0", 1)[0].decode("ascii"))
    return {"target": board["target"], "flash": board["memory"]["flash_mb"],
            "compatibility": compatibility_id(selection), "key": keys[0].lower(),
            "minimum": version}


def generate(build, identity):
    canonical = json.dumps(identity, sort_keys=True, separators=(",", ":"))
    digest = hashlib.sha256(canonical.encode()).hexdigest()
    out = build / "recovery" / digest[:16]
    out.mkdir(parents=True, exist_ok=True)
    marker = out / "identity.json"
    if marker.exists():
        require(json.loads(marker.read_text(encoding="utf-8")) == json.loads(canonical),
                "recovery identity mismatch")
    elif (out / "sdkconfig").exists():
        raise ValueError("recovery build has no identity")
    else:
        marker.write_text(canonical + "\n", encoding="utf-8")
    compat = ",".join(str(b) for b in bytes.fromhex(identity["compatibility"]))
    minimum = ",".join(map(str, identity["minimum"]))
    (out / "recovery_identity.h").write_text(
        "#pragma once\n#include <stdint.h>\n"
        f"static const uint8_t eg_recovery_compatibility[32]={{{compat}}};\n"
        f"static const uint16_t eg_recovery_minimum[3]={{{minimum}}};\n", encoding="utf-8")
    (out / "trust.cmake").write_text(f'set(EG_RECOVERY_KEY "{identity["key"]}")\n', encoding="utf-8")
    csv = (ROOT / "partitions.ota-single.csv").as_posix()
    (out / "sdkconfig.defaults").write_text(
        "CONFIG_COMPILER_OPTIMIZATION_SIZE=y\n"
        "CONFIG_PARTITION_TABLE_CUSTOM=y\n"
        f'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="{csv}"\n'
        "CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y\n"
        "CONFIG_ESPTOOLPY_FLASHMODE_DIO=y\n"
        f'CONFIG_ESPTOOLPY_FLASHSIZE_{identity["flash"]}MB=y\n'
        "CONFIG_ESP_CONSOLE_UART_DEFAULT=y\n"
        "CONFIG_ESP_CONSOLE_UART_BAUDRATE=115200\n"
        "CONFIG_ESP_MAIN_TASK_STACK_SIZE=6144\n", encoding="utf-8")
    return out


def build_recovery(build, port=None, allow_unprovisioned=False):
    require(not (port and allow_unprovisioned), "never flash unprovisioned recovery")
    identity = inputs(build, allow_unprovisioned)
    out = generate(build, identity)
    command = native_idf() + ["-B", str(out), f'-DIDF_TARGET={identity["target"]}',
                             f"-DEG_RECOVERY_INPUT={out}", f"-DSDKCONFIG={out / 'sdkconfig'}",
                             f"-DSDKCONFIG_DEFAULTS={out / 'sdkconfig.defaults'}"]
    subprocess.run(command + ["build"], cwd=ROOT / "recovery", check=True)
    image = out / "eg-recovery.bin"
    require(0 < image.stat().st_size <= SINGLE_RECOVERY_BYTES, "recovery image exceeds factory capacity")
    require((out / "partition_table/partition-table.bin").read_bytes() ==
            (build / "partition_table/partition-table.bin").read_bytes(), "recovery and application layout differ")
    flash = read_json(out / "flasher_args.json")
    expected = {0 if identity["target"] == "esp32s3" else 0x2000: "bootloader/bootloader.bin",
                0x8000: "partition_table/partition-table.bin", 0x10000: "eg-recovery.bin",
                SINGLE_DATA_OFFSET: "ota_data_initial.bin"}
    require({int(k,0):v for k,v in flash["flash_files"].items()} == expected,
            "unexpected recovery provisioning map")
    require((out / "ota_data_initial.bin").read_bytes() == b"\xff"*0x2000, "invalid recovery boot metadata")
    size_file = out / "recovery-size.txt"
    subprocess.run(command + ["size", "--format", "text", "--output-file", str(size_file)],
                   cwd=ROOT / "recovery", check=True)
    metrics = parse_size_report(size_file.read_text(encoding="utf-8"))
    require(metrics["diram"] <= (96 if identity["target"]=="esp32s3" else 128)*1024,
            "recovery linked DIRAM budget exceeded")
    project = read_json(out / "project_description.json")
    require(not ({"esp_wifi","esp_netif","lwip","bt","fatfs","esp_http_client","esp_psram"} & set(project["build_components"])),
            "unexpected recovery network, storage, or PSRAM component")
    print(f"Recovery verified: {image.stat().st_size} binary bytes, {metrics['diram']} linked DIRAM bytes")
    if port:
        subprocess.run(command + ["-p", port, "flash"], cwd=ROOT / "recovery", check=True)
    return out


def send_release(port, release):
    """Physical UART development ingress, with per-chunk pacing. No esptool."""
    import serial
    manifest = (release / "firmware.manifest").read_bytes()
    image = release / "firmware.bin"
    require(len(manifest)==148 and manifest[:8]==b"EGU1\x01\x02\x01\x00", "not a single-slot manifest")
    require(image.stat().st_size==int.from_bytes(manifest[8:12],"little"), "image length mismatch")
    with image.open("rb") as f:
        require(hashlib.file_digest(f,"sha256").digest()==manifest[52:84], "image hash mismatch")
    link=serial.Serial(baudrate=115200,timeout=1,write_timeout=5)
    link.dtr=False
    link.rts=False
    link.port=port
    with link, image.open("rb") as f:
        def expect(wanted):
            deadline=time.monotonic()+25
            while time.monotonic()<deadline:
                line=link.readline(256).strip()
                if line==wanted:return
                if line.startswith(b"EG failed"):raise ValueError(line.decode("ascii"))
            raise ValueError(f"recovery response timed out: {wanted!r}")
        expect(b"EG ready")
        link.write(b"EGUP")
        expect(b"EG manifest")
        link.write(manifest)
        while (chunk:=f.read(1024)):
            expect(b"EG chunk")
            link.write(chunk)
        expect(b"EG installed")
    print("Signed image installed; trial boot requires explicit healthy acceptance.")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    subs=parser.add_subparsers(dest="command",required=True)
    for name in ("build","provision"):
        p=subs.add_parser(name)
        p.add_argument("--app-build",type=Path,required=True)
        if name=="provision":p.add_argument("--port",required=True)
        else:p.add_argument("--allow-unprovisioned",action="store_true")
    p=subs.add_parser("send")
    p.add_argument("--port",required=True)
    p.add_argument("--release",type=Path,required=True)
    args=parser.parse_args()
    try:
        if args.command=="send":send_release(args.port,args.release)
        else:build_recovery(args.app_build.resolve(),getattr(args,"port",None),getattr(args,"allow_unprovisioned",False))
    except (ValueError,OSError,KeyError,ImportError,subprocess.CalledProcessError) as exc:
        parser.exit(1,f"Recovery failed: {exc}\n")


if __name__=="__main__":
    main()
