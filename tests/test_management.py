"""Stage 8 management is opt-in and retains one owner-task request slot."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported


class ManagementTests(unittest.TestCase):
    def test_compositions_and_budgets(self):
        modules=load_modules();presets=load_presets(modules)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text(encoding="utf-8"))
        reference=budgets["stage8_foundation_reference"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(modules,presets,board,mode)["selected"],[])
                self.assertEqual(select(modules,presets,board,mode,features=["management"])["selected"],["management"])
            raw=json.loads((ROOT/"tests/fixtures"/f"peripheral-services-{target}.json").read_text())
            board=resolve({raw["id"]:raw},raw["id"],"f4r0")
            services=["management","power","connectivity","storage","tool-runtime","peripheral-manager"]
            chosen=select(modules,presets,board,"generic-configurable",features=services)["selected"]
            self.assertEqual(chosen,sorted(services))
            self.assertTrue(power_sleep_supported(chosen))
            self.assertFalse(power_sleep_supported(chosen+["serial-console"]))
            for case,base,expected in (("management","minimal",["management"]),
                                       ("management-services","peripheral-services",chosen)):
                e=budgets["cases"][target+"/"+case]
                self.assertEqual(e["selected"],expected)
                self.assertEqual(e["baseline"],reference["measurements"][target+"/"+base])
                self.assertEqual(e["reference_run"],reference["run"])
                for k,v in e["baseline"].items():
                    self.assertEqual(e["limit"][k]-v,512 if k=="diram" else 8192)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_management","eg_capabilities","eg_events","eg_lifecycle"]
        includes=["-I"+str(ROOT/"tests/stubs"),"-I"+str(ROOT/"components/eg_platform/include")]+[
            "-I"+str(ROOT/"components"/c/"include") for c in components]
        sources=[ROOT/"tests/management_runtime_test.c"]+[
            ROOT/"components"/c/(c+".c") for c in components]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("management.exe" if os.name=="nt" else "management")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                    "-DCONFIG_IDF_TARGET_"+target.upper()+"=1",*includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
