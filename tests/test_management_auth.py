"""Stage 8J-L bounded versioned API, authentication and provisioning."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

class ManagementAuthTests(unittest.TestCase):
    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_management","eg_management_api","eg_management_auth","eg_config","eg_capabilities","eg_events","eg_platform"]
        includes=["-I"+str(ROOT/"tests"/p) for p in ("auth_stubs","stubs")]+[
            "-I"+str(ROOT/"components"/c/"include") for c in components]
        sources=["eg_management/eg_management.c","eg_management_api/eg_management_api.c","eg_management_auth/eg_management_auth.c",
            "eg_config/eg_auth_store.c","eg_config/eg_config.c","eg_capabilities/eg_capabilities.c","eg_events/eg_events.c"]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("auth.exe" if os.name=="nt" else "auth")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target.upper()+"=1",
                    *includes,str(ROOT/"tests/management_auth_test.c"),*[str(ROOT/"components"/p) for p in sources],"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)

    def test_compositions(self):
        modules=load_modules();presets=load_presets(modules)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text(encoding="utf-8"))
        ref=budgets["stage8_auth_reference"]
        base=["system-diagnostics","system-info","system-time","management-config"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(modules,presets,board,mode)["selected"],[])
                self.assertEqual(select(modules,presets,board,mode,features=["management-api"])["selected"],["management","management-api"])
                self.assertEqual(select(modules,presets,board,mode,features=["management-auth"])["selected"],["management","management-api","management-auth"])
            raw=json.loads((ROOT/"tests/fixtures"/f"peripheral-services-{target}.json").read_text())
            fixture=resolve({raw["id"]:raw},raw["id"],"f4r0")
            for case,features,profile,prior,flash,ram in (
                ("management-api",base+["management-api"],board,"management-config",4096,256),
                ("management-auth",base+["management-auth"],board,"management-config",32768,2048),
                ("management-auth-coexist",base+["management-auth","power","connectivity","storage","tool-runtime","peripheral-manager"],fixture,"management-config-coexist",32768,2048)):
                entry=budgets["cases"][target+"/"+case]
                self.assertEqual(entry["selected"],sorted(select(modules,presets,profile,"generic-configurable",features=features)["selected"]))
                self.assertEqual(entry["baseline"],ref["measurements"][target+"/"+prior])
                self.assertEqual(entry["reference_run"],ref["run"])
                for k,v in entry["baseline"].items():
                    self.assertEqual(entry["limit"][k]-v,ram if k=="diram" else flash)
            self.assertTrue(power_sleep_supported(["power","management","management-api","management-auth"]))
