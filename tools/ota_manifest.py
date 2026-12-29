"""Create the fixed ESPGeneric EGU1 signed OTA release manifest offline."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import sys

from tools.board_profiles import ProfileError, read_json, require
from tools.ota_profile import compatibility_id, slot_bytes, layout_version
from tools.verify_stage0 import verify_artifacts

SPKI_P256 = bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d030107034200")
CHIPS = {"esp32s3": 9, "esp32p4": 18}


def openssl(*args, data=None):
    return subprocess.run(["openssl", *map(str, args)], input=data,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True).stdout


def key_hex(key):
    der = openssl("pkey", "-in", key, "-pubout", "-outform", "DER")
    require(der.startswith(SPKI_P256) and len(der) == len(SPKI_P256) + 65
            and der[len(SPKI_P256)] == 4, "signing key must be P-256 (prime256v1)")
    return der[len(SPKI_P256):].hex()


def version_fields(value):
    require(re.fullmatch(r"(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})", value),
            "version must be canonical major.minor.patch")
    fields = tuple(map(int, value.split(".")))
    require(max(fields) <= 65535, "version field exceeds uint16")
    return fields


def prefix(selection, image):
    require(bool({"ota", "ota-single"} & set(selection["selected"])), "OTA feature is not selected")
    require(80 <= len(image) <= slot_bytes(selection) and len(image) % 16 == 0, "invalid OTA image size")
    require(image[0] == 0xe9 and 1 <= image[1] <= 16 and image[23] == 1
            and CHIPS.get(selection["target"]) == struct.unpack_from("<H", image, 12)[0],
            "invalid image header or target")
    require(struct.unpack_from("<I", image, 32)[0] == 0xabcd5432, "missing native app descriptor")
    field = image[48:80]
    require(b"\0" in field, "unterminated app version")
    version = version_fields(field.split(b"\0", 1)[0].decode("ascii"))
    return (struct.pack("<4sBBBBIHHHH", b"EGU1", 1, layout_version(selection), 1, 0, len(image), *version, 0)
            + bytes.fromhex(compatibility_id(selection)) + hashlib.sha256(image).digest())


def raw_signature(der):
    require(len(der) >= 8 and der[0] == 0x30 and der[1] == len(der) - 2, "invalid ECDSA DER")
    offset = 2
    raw = bytearray()
    for _ in range(2):
        require(offset + 2 <= len(der) and der[offset] == 2, "invalid ECDSA integer")
        size = der[offset + 1]
        offset += 2
        require(1 <= size <= 33 and offset + size <= len(der), "invalid ECDSA integer size")
        value = der[offset:offset + size]
        offset += size
        require(not (value[0] & 128) and (size == 1 or value[0] != 0 or value[1] & 128),
                "invalid ECDSA integer encoding")
        number = int.from_bytes(value, "big")
        require(0 < number < 2**256, "invalid ECDSA integer value")
        raw.extend(number.to_bytes(32, "big"))
    require(offset == len(der), "trailing ECDSA signature data")
    return bytes(raw)


def sign_manifest(selection, image, key):
    key_hex(key)
    message = prefix(selection, image)
    return message + raw_signature(openssl("dgst", "-sha256", "-sign", key, data=message))


def release_pair(selection, image, key, output, trust_key):
    """Publish a signed, immutable-name pair in a new directory.
    The manifest is written last; never overwrite a previous release.
    The selected build must contain the exact signing public key.
    """
    require(key_hex(key) == trust_key.lower(), "signing key does not match firmware trust anchor")
    manifest = sign_manifest(selection, image, key)
    output.mkdir()
    written = []
    try:
        for name, data in (("firmware.bin", image), ("firmware.manifest", manifest)):
            path = output / name
            with path.open("xb") as out:
                written.append(path)
                out.write(data)
    except OSError:
        for path in reversed(written):
            path.unlink()
        output.rmdir()
        raise
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    public = sub.add_parser("key-hex")
    public.add_argument("--key", type=Path, required=True)
    package = sub.add_parser("package")
    package.add_argument("--key", type=Path, required=True)
    package.add_argument("--build", type=Path, required=True)
    package.add_argument("--output", type=Path, required=True)
    release = sub.add_parser("release")
    release.add_argument("--key", type=Path, required=True)
    release.add_argument("--build", type=Path, required=True)
    release.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.command == "key-hex":
            print(key_hex(args.key))
        else:
            build = args.build.resolve()
            board = read_json(build / "generated/board/selection.json")
            selection = read_json(build / "generated/composition/selection.json")
            verify_artifacts(build, board, selection)
            image = (build / "espgeneric.bin").read_bytes()
            if args.command == "release":
                config = (build / "sdkconfig").read_text(encoding="utf-8")
                key_name = "EG_SINGLE_TRUST_KEY_HEX" if layout_version(selection) == 2 else "EG_OTA_TRUST_KEY_HEX"
                anchor = re.findall(r'^CONFIG_' + key_name + r'="([0-9a-fA-F]{130})"$', config, re.M)
                require(len(anchor) == 1, "build has no provisioned OTA trust anchor")
                release_pair(selection, image, args.key, args.output, anchor[0])
                print(f"Signed release pair: {args.output}")
            else:
                manifest = sign_manifest(selection, image, args.key)
                with args.output.open("xb") as out:
                    out.write(manifest)
                print(f"Signed {len(manifest)}-byte manifest: {args.output}")
    except (ProfileError, OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"OTA signing failed: {exc}\n")


if __name__ == "__main__":
    main()
