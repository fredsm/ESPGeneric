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
import os
import struct
import tempfile

from tools.board_profiles import ROOT, read_json, require, validate_board, load_registry
from tools.board_bindings import CONSOLE_PINS
from tools.build import native_idf
from tools.ota_manifest import prefix, version_fields, SPKI_P256, openssl
from tools.ota_profile import compatibility_id, SINGLE_RECOVERY_BYTES, SINGLE_DATA_OFFSET, SINGLE_SLOT_BYTES, firmware_sd_device, network_recovery, recovery_network_binding, NET_RECOVERY_BYTES, NET_DATA_OFFSET
from tools.verify_stage0 import verify_artifacts, parse_size_report
from tools.verify_composition import verify_partitions


def inputs(build, allow_unprovisioned=False):
    board = read_json(build / "generated/board/selection.json")
    selection = read_json(build / "generated/composition/selection.json")
    verify_artifacts(build, board, selection)
    require("ota-single" in selection["selected"], "select ota-single in the main build")
    verify_partitions((build / "partition_table/partition-table.bin").read_bytes(),
                      False, board["memory"]["flash_mb"], single=True, net_recovery=network_recovery(selection))
    config = (build / "sdkconfig").read_text(encoding="utf-8")
    keys = re.findall(r'^CONFIG_EG_SINGLE_TRUST_KEY_HEX="([0-9a-fA-F]*)"$', config, re.M)
    require(len(keys) == 1 and (re.fullmatch(r"04[0-9a-fA-F]{128}", keys[0]) or
                                (allow_unprovisioned and not keys[0])),
            "provision a P-256 public trust key before recovery build")
    image = (build / "espgeneric.bin").read_bytes()
    prefix(selection, image)
    version = version_fields(image[48:80].split(b"\0", 1)[0].decode("ascii"))
    identity = {"target": board["target"], "flash": board["memory"]["flash_mb"],
                "compatibility": compatibility_id(selection), "key": keys[0].lower(), "minimum": version}
    if network_recovery(selection):
        identity["network"] = recovery_network_binding(board, selection["selected"])
        # Read the exact bytes generated into the main build; never read a
        # possibly changed external CA file during subsequent provisioning.
        header = (build / "esp-idf/eg_firmware_update/firmware_ca.h").read_text(encoding="ascii")
        require(re.fullmatch(r"static const unsigned char release_ca\[\]=\{(?:0x[0-9a-fA-F]{2},)*0\};\s*", header) is not None,
                "invalid generated firmware CA")
        ca = bytes(int(x,16) for x in re.findall(r"0x([0-9a-fA-F]{2})", header))
        require(len(ca)<=8191 and (bool(ca) or allow_unprovisioned), "network recovery needs a provisioned HTTPS CA")
        identity["ca"] = ca.hex()
    return identity


def sd_binding(board, device_id):
    """Recovery never probes pins; select exactly one verified dedicated SD binding."""
    require(board.get("schema_version") in (2, 3) and board.get("routing_verified"),
            "native SD recovery requires verified v2 board routing")
    matches = [d for d in board["devices"] if d["id"] == device_id and
               d["driver"] in ("storage-sdspi", "storage-sdmmc")]
    require(len(matches) == 1, "select exactly one declared SD memory device")
    d = matches[0]
    i = next(i for i in board["interfaces"] if i["id"] == d["interface"])
    require(sum(x.get("interface") == i["id"] for x in board["devices"]) == 1,
            "recovery SD interface must be dedicated")
    result = {"kind": i["kind"], "instance": i["instance"], "pins": i["pins"]}
    if i["kind"] == "spi":
        result["cs"] = d["cs"]
    else:
        require(i["kind"] == "sdmmc" and i["io_voltage_mv"] == 3300,
                "recovery SD requires fixed 3.3 V SDMMC")
        result["width"] = i["width"]
    return result


def ci_sd_binding(target):
    """Synthetic compile-only route; never accepted for provisioning."""
    board = dict(load_registry()["generic-" + target])
    board.update(schema_version=2, routing_verified=True, id="recovery-ci-"+target,
                 identity={"manufacturer":"Test only","model":"SD recovery","revision":"1"},
                 routing_reference="Synthetic compile-only route; never flash",
                 reserved_pins=sorted(CONSOLE_PINS[target]), assignable_pins=list(range(1,8)),
                 input_only_pins=[])
    if target == "esp32s3":
        board.update(interfaces=[dict(id="sd-bus",kind="spi",instance=1,
                                      pins=dict(sclk=1,mosi=2,miso=3),rate=10_000_000)],
                     devices=[dict(id="sd-slot",driver="storage-sdspi",kind="spi",interface="sd-bus",
                                   cs=4,clock_hz=4_000_000,mode=0,cs_active_high=False)])
    else:
        board.update(interfaces=[dict(id="sd-bus",kind="sdmmc",instance=1,width=4,io_voltage_mv=3300,
                                      pins=dict(clk=1,cmd=2,d0=3,d1=4,d2=5,d3=6),rate=20_000_000)],
                     devices=[dict(id="sd-slot",driver="storage-sdmmc",kind="sdmmc",interface="sd-bus")])
    return sd_binding(validate_board(board),"sd-slot")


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
        f"static const uint16_t eg_recovery_minimum[3]={{{minimum}}};\n" +
        ("#define EG_REC_SD_AUTO 1\n" if identity.get("sd_auto") else ""), encoding="utf-8")
    sd = identity.get("sd")
    defines = []
    if sd:
        defines = [f"#define EG_REC_SD_SLOT {sd['instance']}"]
        defines += [f"#define EG_REC_SD_{name.upper()} {pin if pin is not None else -1}"
                    for name,pin in sd["pins"].items()]
        defines.append(f"#define EG_REC_SD_{'CS' if sd['kind']=='spi' else 'WIDTH'} {sd['cs'] if sd['kind']=='spi' else sd['width']}")
    (out / "recovery_sd_config.h").write_text("#pragma once\n" + "\n".join(defines)+"\n",encoding="utf-8")
    net = identity.get("network")
    net_defines = []
    if net and net["kind"] == "ethernet":
        net_defines = [f"#define EG_REC_NET_{name.upper()} {pin if pin is not None else -1}" for name,pin in net["pins"].items()]
        net_defines.append(f"#define EG_REC_NET_PHY {net['phy_address']}")
    (out / "recovery_net_config.h").write_text("#pragma once\n"+"\n".join(net_defines)+"\n",encoding="utf-8")
    ca = bytes.fromhex(identity.get("ca", ""))
    (out / "recovery_ca.h").write_text("static const unsigned char recovery_ca[]={"+"".join(f"0x{x:02x}," for x in ca)+"0};\n",encoding="ascii")
    (out / "trust.cmake").write_text(f'set(EG_RECOVERY_KEY "{identity["key"]}")\n'
                                    f'set(EG_RECOVERY_SD "{sd["kind"] if sd else "none"}")\n'
                                    f'set(EG_RECOVERY_NET "{net["kind"] if net else "none"}")\n'
                                    f'set(EG_RECOVERY_SD_AUTO {"1" if identity.get("sd_auto") else "0"})\n', encoding="utf-8")
    csv = (ROOT / ("partitions.ota-single-net.csv" if net else "partitions.ota-single.csv")).as_posix()
    (out / "sdkconfig.defaults").write_text(
        "CONFIG_COMPILER_OPTIMIZATION_SIZE=y\n"
        "CONFIG_PARTITION_TABLE_CUSTOM=y\n"
        f'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="{csv}"\n'
        "CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y\n"
        "CONFIG_ESPTOOLPY_FLASHMODE_DIO=y\n"
        f'CONFIG_ESPTOOLPY_FLASHSIZE_{identity["flash"]}MB=y\n'
        "CONFIG_ESP_CONSOLE_UART_DEFAULT=y\n"
        "CONFIG_ESP_CONSOLE_UART_BAUDRATE=115200\n" +
        ("CONFIG_ESP_MAIN_TASK_STACK_SIZE=12288\n" if net else "CONFIG_ESP_MAIN_TASK_STACK_SIZE=6144\n") +
        ((ROOT / "sdkconfig.ota-https.defaults").read_text(encoding="utf-8")+"\n"+
         ((ROOT / "sdkconfig.wifi-native.defaults").read_text(encoding="utf-8")+(ROOT / "sdkconfig.wifi-sta-only.defaults").read_text(encoding="utf-8")
          if net["kind"] == "wifi" else (ROOT / "sdkconfig.ethernet-native.defaults").read_text(encoding="utf-8")) if net else "") +
        ("CONFIG_FATFS_LFN_NONE=y\nCONFIG_FATFS_VOLUME_COUNT=1\nCONFIG_FATFS_FS_LOCK=2\n"
         "# CONFIG_FATFS_PER_FILE_CACHE is not set\n"
         "# CONFIG_SPI_MASTER_ISR_IN_IRAM is not set\n" if sd else ""), encoding="utf-8")
    return out


def recovery_size_metrics(stdout, size_file):
    # IDF emits the table to --output-file and the image summary to stdout.
    # Match the normal application's complete report; never accept a partial
    # table or reuse a report from an earlier build.
    require(size_file.is_file() and size_file.stat().st_size > 0,
            "native SDK did not generate recovery size table")
    table = size_file.read_text(encoding="utf-8")
    return parse_size_report(stdout + "\n" + table)


def verify_network_recovery_symbols(symbols, kind):
    radio = "esp_wifi_start" if kind == "wifi" else "esp_eth_start"
    required = {radio, "eg_rec_link_start", "eg_rec_http_open",
                "esp_http_client_open", "esp_http_client_read", "mbedtls_ecdsa_verify"}
    require(required <= symbols, "network recovery code missing from linked image")


def der_signature(raw):
    require(len(raw) == 64, "invalid signature length")
    body = bytearray()
    for chunk in (raw[:32], raw[32:]):
        value = chunk.lstrip(b"\0")
        require(bool(value), "invalid ECDSA integer")
        if value[0] & 128:
            value = b"\0" + value
        body.extend(bytes((2, len(value))) + value)
    return bytes((0x30, len(body))) + body


def verify_release(identity, manifest, image):
    """Verify a layout-2 pair against the provisioned recovery identity.

    Host staging is not a boot authorization. Recovery must still perform
    its independent signature, version-floor and flash-content checks.
    """
    key = identity["key"]
    require(re.fullmatch(r"04[0-9a-fA-F]{128}", key) is not None,
            "recovery identity has no provisioned P-256 trust anchor")
    require(len(manifest) == 148 and manifest[:8] == b"EGU1\x01\x02\x01\x00" and
            manifest[18:20] == b"\0\0", "invalid single-slot manifest")
    require(manifest[20:52] == bytes.fromhex(identity["compatibility"]), "incompatible recovery identity")
    size, major, minor, patch = struct.unpack_from("<IHHH", manifest, 8)
    require(80 <= size <= SINGLE_SLOT_BYTES and size % 16 == 0,
            "invalid single-slot image size")
    require((major, minor, patch) >= tuple(identity["minimum"]), "below provisioning version floor")
    with tempfile.TemporaryDirectory() as tmp:
        pub = Path(tmp) / "public.pem"
        sig = Path(tmp) / "signature.der"
        pub.write_bytes(openssl("pkey", "-pubin", "-inform", "DER", "-pubout",
                                data=SPKI_P256 + bytes.fromhex(key)))
        sig.write_bytes(der_signature(manifest[84:]))
        openssl("dgst", "-sha256", "-verify", pub, "-signature", sig, data=manifest[:84])
    with image.open("rb") as source:
        require(os.fstat(source.fileno()).st_size == size, "image length mismatch")
        header = source.read(80)
        chip = {"esp32s3": 9, "esp32p4": 18}.get(identity["target"])
        require(len(header) == 80 and header[0] == 0xe9 and 1 <= header[1] <= 16 and
                header[23] == 1 and struct.unpack_from("<H", header, 12)[0] == chip and
                struct.unpack_from("<I", header, 32)[0] == 0xabcd5432, "invalid native image header")
        field = header[48:80]
        require(b"\0" in field and version_fields(field.split(b"\0", 1)[0].decode("ascii")) ==
                (major, minor, patch), "image version mismatch")
        source.seek(0)
        require(hashlib.file_digest(source, "sha256").digest() == manifest[52:84], "image hash mismatch")
    return size


def stage_sd(identity, release, card, backup=False):
    """Copy an authenticated release to a new FAT-compatible SD directory.

    The manifest is the final commit marker. Never replace an existing
    candidate or backup or trust incomplete files after media interruption.
    """
    require(card.is_dir(), "SD destination must be an existing directory")
    with (release / "firmware.manifest").open("rb") as source:
        manifest = source.read(149)
    image = release / "firmware.bin"
    size = verify_release(identity, manifest, image)
    dest = card / ("EGBACKUP" if backup else "EGUPDATE")
    dest.mkdir()
    created = []
    try:
        staged = dest / "firmware.bin"
        with image.open("rb") as source, staged.open("xb") as target:
            created.append(staged)
            remaining = size
            while remaining:
                chunk = source.read(min(65536, remaining))
                require(bool(chunk), "source changed during copy")
                target.write(chunk)
                remaining -= len(chunk)
            require(not source.read(1), "source grew during copy")
            target.flush()
            os.fsync(target.fileno())
        verify_release(identity, manifest, staged)
        marker = dest / "firmware.mft"
        with marker.open("xb") as target:
            created.append(marker)
            target.write(manifest)
            target.flush()
            os.fsync(target.fileno())
        require(marker.read_bytes() == manifest, "manifest readback mismatch")
        return dest
    except (OSError, ValueError, subprocess.CalledProcessError):
        for path in reversed(created):
            path.unlink()
        dest.rmdir()
        raise


def build_recovery(build, port=None, allow_unprovisioned=False, sd=None, ci_sd=False):
    require(not (port and allow_unprovisioned), "never flash unprovisioned recovery")
    identity = inputs(build, allow_unprovisioned)
    require(not ci_sd or (allow_unprovisioned and not port and not sd and not identity["key"]),
            "synthetic SD route is compile-only with an empty anchor")
    selection = read_json(build / "generated/composition/selection.json")
    board = read_json(build / "generated/board/selection.json")
    if identity.get("network"):
        require(not sd and not ci_sd, "network recovery is a separate layout and cannot select SD recovery")
    if "firmware-sd" in selection["selected"]:
        pinned = firmware_sd_device(board, selection["selected"])
        require(not ci_sd and (sd is None or sd == pinned),
                "firmware-sd recovery must use the application SD binding")
        sd = pinned
        identity["sd_auto"] = True
    if sd:
        identity["sd"] = sd_binding(board, sd)
    elif ci_sd:
        identity["sd"] = ci_sd_binding(identity["target"])
        identity["ci_only"] = True
    out = generate(build, identity)
    command = native_idf() + ["-B", str(out), f'-DIDF_TARGET={identity["target"]}',
                             f"-DEG_RECOVERY_INPUT={out}", f"-DSDKCONFIG={out / 'sdkconfig'}",
                             f"-DSDKCONFIG_DEFAULTS={out / 'sdkconfig.defaults'}"]
    subprocess.run(command + ["build"], cwd=ROOT / "recovery", check=True)
    image = out / "eg-recovery.bin"
    flash_limit = min(NET_RECOVERY_BYTES, 0x140000) if identity.get("network") else SINGLE_RECOVERY_BYTES
    require(0 < image.stat().st_size <= flash_limit, "recovery image exceeds factory capacity or network budget")
    require((out / "partition_table/partition-table.bin").read_bytes() ==
            (build / "partition_table/partition-table.bin").read_bytes(), "recovery and application layout differ")
    flash = read_json(out / "flasher_args.json")
    expected = {0 if identity["target"] == "esp32s3" else 0x2000: "bootloader/bootloader.bin",
                0x8000: "partition_table/partition-table.bin", 0x10000: "eg-recovery.bin",
                (NET_DATA_OFFSET if identity.get("network") else SINGLE_DATA_OFFSET): "ota_data_initial.bin"}
    require({int(k,0):v for k,v in flash["flash_files"].items()} == expected,
            "unexpected recovery provisioning map")
    require((out / "ota_data_initial.bin").read_bytes() == b"\xff"*0x2000, "invalid recovery boot metadata")
    size_file = out / "recovery-size.txt"
    require(not size_file.is_symlink(), "invalid recovery size report path")
    if size_file.exists():
        size_file.unlink()
    result = subprocess.run(command + ["size", "--format", "text", "--output-file", str(size_file)],
                            cwd=ROOT / "recovery", stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, encoding="utf-8")
    print(result.stdout, end="")
    result.check_returncode()
    metrics = recovery_size_metrics(result.stdout, size_file)
    diram_limit = (160 if identity.get("network") else (96 if identity["target"]=="esp32s3" else 128))*1024
    require(metrics["diram"] <= diram_limit,
            "recovery linked DIRAM budget exceeded")
    project = read_json(out / "project_description.json")
    banned = {"esp_wifi","esp_netif","lwip","bt","esp_http_client","esp_psram"}
    components = set(project["build_components"])
    if identity.get("network"):
        expected_net = {"esp_netif", "lwip", "esp_http_client", "esp_wifi" if identity["network"]["kind"] == "wifi" else "esp_eth"}
        require(expected_net <= components and not ({"bt", "fatfs"} & components), "unexpected network recovery component set")
        require(("esp_wifi" in components) == (identity["network"]["kind"] == "wifi"), "unexpected recovery radio")
        compiler = Path(project["c_compiler"])
        require(compiler.name.endswith("gcc"), "unexpected compiler name")
        nm = compiler.with_name(compiler.name[:-3] + "nm")
        output = subprocess.run([str(nm), "-g", "--defined-only", str(out / "eg-recovery.elf")],
                                check=True, capture_output=True, text=True)
        symbols = {line.split()[-1] for line in output.stdout.splitlines() if line.split()}
        verify_network_recovery_symbols(symbols, identity["network"]["kind"])
    else:
        require(not (banned & components) and ("fatfs" in components) == bool(identity.get("sd")),
                "unexpected recovery network, storage, or PSRAM component")
    print(f"Recovery verified: {image.stat().st_size} binary bytes, {metrics['diram']} linked DIRAM bytes")
    print(f"Recovery budgets: flash {image.stat().st_size}/{flash_limit} bytes, DIRAM {metrics['diram']}/{diram_limit} bytes")
    if port:
        subprocess.run(command + ["-p", port, "flash"], cwd=ROOT / "recovery", check=True)
    return out


def send_release(port, release):
    """Physical UART development ingress, with per-chunk pacing. No esptool."""
    import serial
    # Accept an ordinary release or the 8.3-format SD staging directory.
    candidates = [release / name for name in ("firmware.manifest", "firmware.mft")
                  if (release / name).is_file()]
    require(len(candidates) == 1, "missing or ambiguous release manifest")
    with candidates[0].open("rb") as source:
        manifest = source.read(149)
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
        p.add_argument("--sd",help="explicit verified board SD device ID")
        if name=="provision":p.add_argument("--port",required=True)
        else:
            p.add_argument("--allow-unprovisioned",action="store_true")
            p.add_argument("--ci-sd",action="store_true",help="synthetic compile-only routing")
    p=subs.add_parser("stage-sd")
    p.add_argument("--recovery-build",type=Path,required=True)
    p.add_argument("--release",type=Path,required=True)
    p.add_argument("--card",type=Path,required=True)
    p.add_argument("--backup",action="store_true",help="archive a signed release, not a device-state snapshot")
    p=subs.add_parser("send")
    p.add_argument("--port",required=True)
    p.add_argument("--release",type=Path,required=True)
    args=parser.parse_args()
    try:
        if args.command=="send":send_release(args.port,args.release)
        elif args.command=="stage-sd":
            identity=read_json(args.recovery_build / "identity.json")
            dest=stage_sd(identity,args.release,args.card,args.backup)
            print(f"Verified signed release staged: {dest}; safely eject the SD card.")
        else:build_recovery(args.app_build.resolve(),getattr(args,"port",None),getattr(args,"allow_unprovisioned",False),
                            args.sd,getattr(args,"ci_sd",False))
    except (ValueError,OSError,KeyError,ImportError,subprocess.CalledProcessError) as exc:
        parser.exit(1,f"Recovery failed: {exc}\n")


if __name__=="__main__":
    main()
