"""Optional Stage 9 automation foundation on both native targets."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

class AutomationTests(unittest.TestCase):
    def test_compositions_and_budgets(self):
        modules=load_modules(); presets=load_presets(modules)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        ref=budgets["stage9_foundation_reference"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(modules,presets,board,mode)["selected"],[])
                self.assertEqual(sorted(select(modules,presets,board,mode,features=["automation"])["selected"]),
                                 ["automation","tool-runtime"])
            for case,base in (("automation","tool-runtime"),("automation-coexist","stage8-local-complete")):
                entry=budgets["cases"][target+"/"+case]
                self.assertEqual(entry["baseline"],ref["measurements"][target+"/"+base])
                self.assertEqual(entry["reference_run"],ref["run"])
                self.assertEqual(entry["selected"],sorted(budgets["cases"][target+"/"+base]["selected"]+["automation"]))
                for k,v in entry["baseline"].items():
                    self.assertEqual(entry["limit"][k]-v,1536 if k=="diram" else 8192)

    def test_dispatch_compositions(self):
        modules=load_modules(); presets=load_presets(modules)
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                chosen=select(modules,presets,board,mode,features=["automation-dispatch","power"])["selected"]
                self.assertEqual(sorted(chosen),["automation","automation-dispatch","power","tool-runtime"])
                self.assertTrue(power_sleep_supported(chosen))
                self.assertFalse(power_sleep_supported([x for x in chosen if x!="automation-dispatch"]))
                self.assertTrue(power_sleep_supported(chosen+["automation-persistence"]))
                self.assertFalse(power_sleep_supported(chosen+["serial-console"]))
                self.assertFalse(power_sleep_supported(chosen+["ui-render"]))

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc")); self.assertIsNotNone(cc)
        components=["eg_automation_dispatch","eg_automation","eg_tools","eg_capabilities","eg_events"]
        includes=["-I"+str(ROOT/"tests/stubs")]+[
            "-I"+str(ROOT/"components"/c/"include") for c in components+["eg_platform","eg_resources"]]
        sources=[ROOT/"tests/automation_runtime_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("automation.exe" if os.name=="nt" else "automation")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                    "-DCONFIG_IDF_TARGET_"+target.upper()+"=1",*includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
