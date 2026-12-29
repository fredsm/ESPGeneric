"""Independent OpenSSL verification of the host release manifest format."""
import hashlib
import shutil
import struct
import tempfile
import unittest
from pathlib import Path

from tools.board_profiles import ProfileError
from tools.ota_manifest import key_hex, openssl, prefix, sign_manifest, version_fields, release_pair
from tools.ota_profile import compatibility_id


def der_signature(raw):
    body = b""
    for chunk in (raw[:32], raw[32:]):
        chunk = chunk.lstrip(b"\0") or b"\0"
        if chunk[0] & 128:
            chunk = b"\0" + chunk
        body += bytes((2, len(chunk))) + chunk
    return bytes((0x30, len(body))) + body


class OtaManifestTests(unittest.TestCase):
    def test_offline_signing(self):
        self.assertIsNotNone(shutil.which("openssl"))
        with tempfile.TemporaryDirectory() as tmp:
            key = Path(tmp) / "private.pem"
            pub = Path(tmp) / "public.pem"
            sig = Path(tmp) / "signature.der"
            openssl("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", key)
            pub.write_bytes(openssl("pkey", "-in", key, "-pubout"))
            self.assertEqual(len(key_hex(key)), 130)
            for target, chip in (("esp32s3", 9), ("esp32p4", 18)):
                selection = {"target": target, "board_fingerprint": "board", "variant": "f4r0",
                             "selected": ["ota"]}
                image = bytearray(128)
                image[0], image[1], image[23] = 0xe9, 1, 1
                struct.pack_into("<H", image, 12, chip)
                struct.pack_into("<I", image, 32, 0xabcd5432)
                image[48:54] = b"1.2.3\0"
                manifest = sign_manifest(selection, image, key)
                self.assertEqual(len(manifest), 148)
                self.assertEqual(manifest[:20], struct.pack("<4sBBBBIHHHH", b"EGU1",1,1,1,0,128,1,2,3,0))
                self.assertEqual(manifest[20:52], bytes.fromhex(compatibility_id(selection)))
                self.assertEqual(manifest[52:84], hashlib.sha256(image).digest())
                release=Path(tmp)/target
                signed=release_pair(selection,image,key,release,key_hex(key))
                self.assertEqual((release/"firmware.bin").read_bytes(),image)
                self.assertEqual((release/"firmware.manifest").read_bytes(),signed)
                self.assertEqual(signed[:84],manifest[:84])
                with self.assertRaises(FileExistsError):
                    release_pair(selection,image,key,release,key_hex(key))
                with self.assertRaises(ProfileError):
                    release_pair(selection,image,key,Path(tmp)/"wrong","04"+"00"*64)
                self.assertFalse((Path(tmp)/"wrong").exists())
                sig.write_bytes(der_signature(manifest[84:]))
                self.assertIn(b"Verified OK", openssl("dgst", "-sha256", "-verify", pub, "-signature", sig, data=manifest[:84]))
                from subprocess import CalledProcessError
                with self.assertRaises(CalledProcessError):
                    openssl("dgst", "-sha256", "-verify", pub, "-signature", sig, data=manifest[:83]+b"X")
                with self.assertRaises(ProfileError):
                    prefix(dict(selection, selected=[]), image)
                image[23] = 0
                with self.assertRaises(ProfileError):
                    prefix(selection, image)
            bad = Path(tmp) / "other.pem"
            openssl("ecparam", "-name", "secp384r1", "-genkey", "-noout", "-out", bad)
            with self.assertRaises(ProfileError):
                key_hex(bad)

    def test_version(self):
        self.assertEqual(version_fields("0.65535.1"), (0,65535,1))
        for value in ("0.0", "01.2.3", "0.0.65536", "1.2.3-dev", "1.2.3\n"):
            with self.assertRaises(ProfileError):
                version_fields(value)
