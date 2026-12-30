import copy
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from tools.board_profiles import ROOT, ProfileError, load_registry, validate_board, resolve as resolve_board
from tools.build_selection import load_modules, load_presets, resolve
from tools.ci_matrix import load_cases, choose, key, matrix_shards, IDENTITY
from tools.ota_profile import firmware_sd_device

class FirmwareSdTests(unittest.TestCase):
    def test_composition_and_shards(self):
        cases,modules=load_cases()
        self.assertGreaterEqual(len(cases),259)
        legacy=[{k:r[k] for k in IDENTITY} for r in cases[:256]]
        self.assertEqual(hashlib.sha256(json.dumps(legacy,sort_keys=True,separators=(",",":")).encode()).hexdigest(),
                         "e2d392299c2baa27e228b1a50e69ea164baa7ac130f0d205151072f7d248b0a9")
        first,second=matrix_shards(cases)
        self.assertEqual((len(first),len(second)),(256,len(cases)-256))
        self.assertEqual(first+second,cases)
        selected,mode,_=choose(cases,modules,"fast",paths=["features/firmware-sd/manifest.json"])
        self.assertEqual(mode,"fast")
        self.assertTrue({"esp32s3/firmware-update-sd","esp32p4/firmware-update-sd","esp32p4/firmware-update-ab"}<=set(map(key,selected)))
        self.assertEqual(len(matrix_shards(selected)[1]),0)
        boards=load_registry();presets=load_presets(modules)
        for target,driver in (("esp32s3","storage-sdspi"),("esp32p4","storage-sdmmc")):
            board=validate_board(json.loads((ROOT/f"tests/fixtures/firmware-sd-{target}.json").read_text()))
            registry={**boards,board["id"]:board}
            resolved=resolve_board(registry,board["id"],"f4r0",target)
            sel=resolve(modules,presets,resolved,features=["firmware-sd"],drivers=[driver])
            self.assertEqual(firmware_sd_device(resolved,sel["selected"]),"sd-slot")
            with self.assertRaises(ProfileError):resolve(modules,presets,resolved,features=["firmware-sd"])
            with self.assertRaises(ProfileError):resolve(modules,presets,resolved,features=["firmware-sd","ota"],drivers=[driver])
            with self.assertRaises(ProfileError):firmware_sd_device(resolved,["storage-sdspi","storage-sdmmc"])
            with self.assertRaises(ProfileError):firmware_sd_device(dict(resolved,routing_verified=False),[driver])
            shared=copy.deepcopy(resolved)
            shared["devices"].append(dict(shared["devices"][0],id="other",driver="spi"))
            with self.assertRaises(ProfileError):firmware_sd_device(shared,[driver])

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","gcc"))
        self.assertIsNotNone(cc)
        comp=ROOT/"components"
        includes=[ROOT/"tests"/d for d in ("ota_stubs","stubs")]
        includes += [comp/c/"include" for c in ("eg_firmware_sd","eg_ota_single","eg_storage","eg_capabilities","eg_events","eg_platform")]
        for target in ("ESP32S3","ESP32P4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("sd.exe" if os.name=="nt" else "sd")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target+"=1",
                    *["-I"+str(i) for i in includes],str(comp/"eg_firmware_sd/eg_firmware_sd.c"),str(ROOT/"tests/firmware_sd_runtime_test.c"),"-lcrypto","-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
