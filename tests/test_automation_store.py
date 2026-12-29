"""Opt-in automation NVS persistence with both native target configurations."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select

class AutomationStoreTests(unittest.TestCase):
    def test_compositions_and_budgets(self):
        mods=load_modules(); presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        reference=budgets["stage9_persistence_reference"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(sorted(select(mods,presets,board,mode,features=["automation"])["selected"]),
                                 ["automation","tool-runtime"])
                self.assertEqual(sorted(select(mods,presets,board,mode,features=["automation-persistence"])["selected"]),
                                 ["automation","automation-persistence","tool-runtime"])
            for name,base in (("automation-persistence","automation"),("automation-persistence-coexist","automation-coexist")):
                entry=budgets["cases"][target+"/"+name]
                self.assertEqual(entry["baseline"],reference["measurements"][target+"/"+base])
                self.assertEqual(entry["reference_run"],reference["run"])
                self.assertEqual(entry["selected"],sorted(budgets["cases"][target+"/"+base]["selected"]+["automation-persistence"]))
                for key,value in entry["baseline"].items():
                    self.assertEqual(entry["limit"][key]-value,64 if key=="diram" else 4096)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc")); self.assertIsNotNone(cc)
        components=["eg_automation","eg_automation_store","eg_tools","eg_capabilities","eg_events","eg_config"]
        includes=["-I"+str(ROOT/"tests/stubs")]+[
            "-I"+str(ROOT/"components"/c/"include") for c in components+["eg_platform","eg_resources"]]
        sources=[ROOT/"tests/automation_store_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
        sources += [ROOT/"components/eg_config/eg_config_automation_blob.c"]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("automation-store.exe" if os.name=="nt" else "automation-store")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                    "-DCONFIG_IDF_TARGET_"+target.upper()+"=1",*includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
