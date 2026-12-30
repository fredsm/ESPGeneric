import hashlib
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools.board_profiles import ROOT, ProfileError, load_registry
from tools.build_selection import load_modules, load_presets, resolve
from tools.board_profiles import resolve as resolve_board
from tools.ota_manifest import prefix, key_hex, openssl, sign_manifest
from tools.ota_profile import compatibility_id, SINGLE_SLOT_BYTES
from tools.verify_composition import verify_partitions
from tools.single_recovery import generate, recovery_size_metrics, stage_sd, verify_release, ci_sd_binding, sd_binding, verify_network_recovery_symbols


class SingleRecoveryTests(unittest.TestCase):
    def test_policy(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "policy.exe"
            subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror",
                            "-I",str(ROOT/"recovery/main"),
                            str(ROOT/"recovery/main/recovery_policy.c"),
                            str(ROOT/"tests/single_recovery_policy_test.c"),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)

    def test_boot_selection(self):
        for sd in (False,True):
            with tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/"boot.exe"
                comp=ROOT/"components/eg_ota_single"
                subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror",
                                *(["-DEG_REC_SD_APP=1"] if sd else []),
                                *["-I"+str(x) for x in (ROOT/"tests/ota_stubs",ROOT/"tests/stubs",
                                   ROOT/"recovery/main",comp/"include",ROOT/"components/eg_firmware_common/include",
                                   ROOT/"components/eg_lifecycle/include",ROOT/"components/eg_events/include")],
                                str(comp/"eg_ota_single.c"),str(comp/"eg_firmware_single.c"),
                                str(ROOT/"components/eg_firmware_common/eg_firmware.c"),str(ROOT/"tests/single_recovery_boot_test.c"),
                                "-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)

    def test_composition_and_signed_identity(self):
        reg = load_registry()
        mods = load_modules()
        presets = load_presets(mods)
        for target, chip in (("esp32s3",9),("esp32p4",18)):
            board = resolve_board(reg,"generic-"+target,"f4r0",target)
            single = resolve(mods,presets,board,features=["ota-single"])
            ab = resolve(mods,presets,board,features=["ota"])
            self.assertNotEqual(compatibility_id(single),compatibility_id(ab))
            with self.assertRaises(ProfileError):
                resolve(mods,presets,board,features=["ota-single","ota"])
            with self.assertRaises(ProfileError):
                resolve(mods,presets,board,features=["ota-single"],drivers=["storage-flash"])
            image=bytearray(SINGLE_SLOT_BYTES)
            image[0],image[1],image[23]=0xe9,1,1
            struct.pack_into("<H",image,12,chip)
            struct.pack_into("<I",image,32,0xabcd5432)
            image[48:54]=b"1.2.3\0"
            self.assertEqual(prefix(single,image)[5],2)
            with self.assertRaises(ProfileError):prefix(ab,image)
            with self.assertRaises(ProfileError):prefix(single,image+bytes(16))

    def test_layout_and_recovery_identity(self):
        rows=[(1,2,0x9000,0x6000,"nvs"),(1,1,0xf000,0x1000,"phy_init"),
              (0,0,0x10000,0x80000,"recovery"),(0,0x10,0x90000,0x300000,"ota_0"),
              (1,2,0x390000,0x3000,"eg_config"),(1,0,0x393000,0x2000,"otadata")]
        def table(rows):
            raw=b"".join(struct.pack("<HBBII16sI",0x50aa,t,s,o,n,l.encode(),0) for t,s,o,n,l in rows)
            raw+=b"\xeb\xeb"+b"\xff"*14+hashlib.md5(raw).digest()
            return raw.ljust(0xc00,b"\xff")
        verify_partitions(table(rows),False,4,single=True)
        with self.assertRaises(ProfileError):verify_partitions(table(rows),False,4,ota=True)
        with self.assertRaises(ProfileError):verify_partitions(table(rows[:-1]),False,4,single=True)
        with tempfile.TemporaryDirectory() as tmp:
            ident={"target":"esp32s3","flash":4,"compatibility":"ab"*32,"minimum":(1,2,3),"key":""}
            a=generate(Path(tmp),ident)
            self.assertEqual(a,generate(Path(tmp),ident))
            self.assertNotEqual(a,generate(Path(tmp),dict(ident,minimum=(1,2,4))))

    def test_split_native_size_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            report = Path(tmp) / "size.txt"
            output = "Executing ninja size...\nTotal image size: 219587 bytes (.bin may be padded larger)\n"
            with self.assertRaises(ProfileError):
                recovery_size_metrics(output, report)
            report.write_text("| DIRAM | 45,678 | 99 |\n", encoding="utf-8")
            self.assertEqual(recovery_size_metrics(output, report), {"image":219587,"diram":45678})
            with self.assertRaises(ProfileError):
                recovery_size_metrics("no summary", report)
            report.write_text("| DIRAM | 1 |\n| DIRAM | 2 |\n", encoding="utf-8")
            with self.assertRaises(ProfileError):
                recovery_size_metrics(output, report)

    def test_network_recovery_linked_code(self):
        common = {"eg_rec_link_start", "eg_rec_http_open", "esp_http_client_open",
                  "esp_http_client_read", "mbedtls_ecdsa_verify"}
        for kind, radio in (("wifi", "esp_wifi_start"), ("ethernet", "esp_eth_start")):
            symbols = common | {radio}
            verify_network_recovery_symbols(symbols, kind)
            for missing in symbols:
                with self.assertRaises(ProfileError):
                    verify_network_recovery_symbols(symbols - {missing}, kind)

    def test_sd_staging(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            key = root / "sign.pem"
            openssl("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", key)
            for target, chip in (("esp32s3",9),("esp32p4",18)):
                selection = {"target": target, "board_fingerprint": "board", "variant": "f4r0",
                             "selected": ["ota-single"]}
                identity = {"target": target, "compatibility": compatibility_id(selection),
                            "key": key_hex(key), "minimum": [1,0,0]}
                release = root / target
                release.mkdir()
                card = release / "card"
                card.mkdir()
                image = bytearray(128)
                image[0],image[1],image[23] = 0xe9,1,1
                struct.pack_into("<H",image,12,chip)
                struct.pack_into("<I",image,32,0xabcd5432)
                image[48:54] = b"1.2.3\0"
                manifest = sign_manifest(selection,image,key)
                (release/"firmware.bin").write_bytes(image)
                (release/"firmware.manifest").write_bytes(manifest)
                for invalid in (dict(identity, minimum=[2,0,0]),dict(identity,key=""),
                                dict(identity,compatibility="00"*32),
                                dict(identity,target="other")):
                    with self.assertRaises(ProfileError):
                        stage_sd(invalid,release,card)
                    self.assertFalse((card/"EGUPDATE").exists())
                with self.assertRaises(subprocess.CalledProcessError):
                    verify_release(identity,manifest[:84]+bytes([manifest[84]^1])+manifest[85:],release/"firmware.bin")
                (release/"firmware.bin").write_bytes(image+b"extra")
                with self.assertRaises(ProfileError):
                    stage_sd(identity,release,card)
                image[-1]^=1
                (release/"firmware.bin").write_bytes(image)
                with self.assertRaises(ProfileError):
                    stage_sd(identity,release,card)
                image[-1]^=1
                (release/"firmware.bin").write_bytes(image)
                dest=stage_sd(identity,release,card)
                self.assertEqual((dest/"firmware.mft").read_bytes(),manifest)
                self.assertEqual((dest/"firmware.bin").read_bytes(),image)
                with self.assertRaises(FileExistsError):
                    stage_sd(identity,release,card)
                archive=stage_sd(identity,release,card,backup=True)
                self.assertEqual(archive.name,"EGBACKUP")
                self.assertEqual((archive/"firmware.mft").read_bytes(),manifest)

    def test_native_sd_policy_and_transactions(self):
        for target, kind in (("esp32s3","spi"),("esp32p4","sdmmc")):
            for auto in (False,True):
                with tempfile.TemporaryDirectory() as tmp:
                    out=Path(tmp)
                    ident={"target":target,"flash":4,"compatibility":"ab"*32,"minimum":[1,0,0],"key":"",
                           "sd":ci_sd_binding(target),"ci_only":True,"sd_auto":auto}
                    self.assertEqual(ident["sd"]["kind"],kind)
                    generated=generate(out,ident)
                    self.assertIn(f'set(EG_RECOVERY_SD "{kind}")',(generated/"trust.cmake").read_text())
                    self.assertEqual("#define EG_REC_SD_AUTO 1" in (generated/"recovery_identity.h").read_text(),auto)
                    exe=out/"sd.exe"
                    includes=[generated,ROOT/"tests/ota_stubs",ROOT/"tests/stubs",ROOT/"tests/recovery_stubs",
                              ROOT/"recovery/main",ROOT/"components/eg_ota"]
                    subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror",
                                    "-DCONFIG_IDF_TARGET_"+target.upper()+"=1",
                                    *["-I"+str(i) for i in includes],
                                    str(ROOT/"tests/single_recovery_sd_test.c"),
                                    str(ROOT/"recovery/main/recovery_policy.c"),"-o",str(exe),"-lcrypto"],check=True)
                    subprocess.run([str(exe)],cwd=out,check=True)
            with self.assertRaises(ProfileError):
                sd_binding(resolve_board(load_registry(),"generic-"+target,"f4r0",target),"sd-slot")

    def test_network_recovery_transactions(self):
        for target, kind in (("esp32s3","wifi"),("esp32p4","ethernet")):
            with tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp)
                generated=generate(out,{"target":target,"flash":8,"compatibility":"ab"*32,
                    "minimum":[1,0,0],"key":"","network":{"kind":kind,"pins":{},"phy_address":1},"ca":"6162"})
                exe=out/"net.exe"
                inc=[generated,ROOT/"tests/ota_https_stubs",ROOT/"tests/ota_stubs",ROOT/"tests/stubs",ROOT/"tests/network_stubs",ROOT/"tests/recovery_stubs",
                     ROOT/"recovery/main",ROOT/"components/eg_ota",ROOT/"components/eg_firmware_recovery_https/include"]
                subprocess.run(["gcc","-D_DEFAULT_SOURCE","-std=c11","-Wall","-Wextra","-Werror",
                    "-DCONFIG_IDF_TARGET_"+target.upper()+"=1",
                    *(["-DEG_REC_NET_WIFI=1"] if kind=="wifi" else []), *["-I"+str(i) for i in inc],
                    str(ROOT/"tests/single_recovery_net_test.c"),str(ROOT/"recovery/main/recovery_policy.c"),
                    str(ROOT/"components/eg_firmware_recovery_https/recovery_request.c"),
                    str(ROOT/"components/eg_firmware_update/eg_firmware_url.c"),"-o",str(exe),"-lcrypto"],check=True)
                subprocess.run([str(exe)],cwd=out,check=True)
