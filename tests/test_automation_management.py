"""Optional local automation management and reference templates."""
import os,shutil,subprocess,tempfile,unittest
from pathlib import Path
from tools.board_profiles import ROOT,load_registry,resolve
from tools.build_selection import load_modules,load_presets,resolve as select

class AutomationManagementTests(unittest.TestCase):
    def test_selection(self):
        mods=load_modules();presets=load_presets(mods)
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("generic-configurable","board-specific"):
                chosen=select(mods,presets,board,mode,features=["automation-management"])["selected"]
                self.assertEqual(sorted(chosen),["automation","automation-dispatch","automation-management","management","tool-runtime"])
                chosen=select(mods,presets,board,mode,features=["automation-reference"])["selected"]
                self.assertEqual(sorted(chosen),["addon-manager","automation","automation-dispatch","automation-management","automation-reference","management","reference-tools","tool-runtime"])

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_automation","eg_automation_dispatch","eg_automation_management","eg_automation_reference","eg_management","eg_tools","eg_reference_tools","eg_capabilities","eg_events"]
        includes=["-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components+["eg_platform","eg_resources","eg_addons","eg_config","eg_memory","eg_system"]]
        sources=[ROOT/"tests/automation_management_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]+[ROOT/"components/eg_automation_management/eg_automation_console.c"]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("automation.exe" if os.name=="nt" else "automation")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target.upper()+"=1",*includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
