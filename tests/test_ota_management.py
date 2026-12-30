"""Local OTA management, physical approval and separate composition."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT,load_registry,resolve
from tools.build_selection import load_modules,load_presets,resolve as select,power_sleep_supported
from tools.ci_matrix import load_cases,choose,key

class OtaManagementTests(unittest.TestCase):
    def test_selection(self):
        rows,mods=load_cases()
        presets=load_presets(mods)
        chosen,mode,_=choose(rows,mods,"fast",paths=["features/ota-management/manifest.json"])
        self.assertEqual(mode,"fast")
        self.assertTrue({key(r) for r in rows if r["group"]=="ota"} <= set(map(key,chosen)))
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            m=select(mods,presets,board,"board-specific",features=["ota-management"])["selected"]
            self.assertEqual(m,["management","ota","ota-activation","ota-management"])
            self.assertTrue(power_sleep_supported(m+["power"]))
            c=select(mods,presets,board,"board-specific",features=["ota-console"])["selected"]
            self.assertEqual(sorted(c),sorted(m+["ota-console","serial-console"]))
            self.assertFalse(power_sleep_supported(c+["power"]))
    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        comp=ROOT/"components"
        names=("eg_ota_management","eg_ota_console","eg_management","eg_capabilities")
        includes=[ROOT/"tests/ota_stubs",ROOT/"tests/stubs"]+[comp/c/"include" for c in
            (*names,"eg_ota","eg_ota_activation","eg_firmware_common","eg_lifecycle","eg_events","eg_platform")]
        for target in ("ESP32S3","ESP32P4"):
            with tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("ota.exe" if os.name=="nt" else "ota")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                    "-DCONFIG_IDF_TARGET_"+target+"=1",*["-I"+str(p) for p in includes],
                    str(ROOT/"tests/ota_management_runtime_test.c"),
                    *[str(comp/c/(c+".c")) for c in names],
                    str(comp/"eg_ota_activation/eg_firmware_ab.c"),str(comp/"eg_firmware_common/eg_firmware.c"),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
