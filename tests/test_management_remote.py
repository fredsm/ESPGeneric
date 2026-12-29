"""Scoped reference tool and storage management operations."""
import os,json
from pathlib import Path
import shutil,subprocess,tempfile,unittest
from tools.board_profiles import ROOT,load_registry,resolve
from tools.build_selection import load_modules,load_presets,resolve as select,power_sleep_supported

class RemoteManagementTests(unittest.TestCase):
    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_management","eg_management_api","eg_management_auth","eg_config","eg_capabilities","eg_events","eg_platform","eg_tools","eg_reference_tools","eg_addons","eg_memory","eg_system","eg_resources","eg_storage","eg_management_tools","eg_management_storage"]
        includes=["-I"+str(ROOT/"tests"/p) for p in ("auth_stubs","stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components]
        sources=[c+"/"+c+".c" for c in ("eg_management","eg_management_api","eg_management_auth","eg_capabilities","eg_events","eg_tools","eg_reference_tools","eg_storage","eg_management_tools","eg_management_storage")]+["eg_storage/eg_fs.c"]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("remote.exe" if os.name=="nt" else "remote")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target.upper()+"=1",*includes,str(ROOT/"tests/management_remote_test.c"),*[str(ROOT/"components"/p) for p in sources],"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
    def test_selection(self):
        mods=load_modules();presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        ref=budgets["stage8_remote_reference"]["measurements"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            self.assertEqual(sorted(select(mods,presets,board,"generic-configurable",features=["management-tools"])["selected"]),["addon-manager","management","management-tools","reference-tools","tool-runtime"])
            self.assertEqual(sorted(select(mods,presets,board,"generic-configurable",features=["management-storage"])["selected"]),["management","management-storage","storage"])
            self.assertNotIn("management-tools",select(mods,presets,board,"generic-configurable",features=["web-panel"])["selected"])
            self.assertTrue(power_sleep_supported(select(mods,presets,board,"generic-configurable",features=["management-tools","management-storage","power"])["selected"]))
            fixture=json.loads((ROOT/"tests/fixtures"/f"peripheral-services-{target}.json").read_text())
            fixture=resolve({fixture["id"]:fixture},fixture["id"],"f4r0")
            for case,profile,base,flash,ram,features in (
                ("management-tools",board,"reference-tools",8192,512,["management-tools"]),
                ("management-storage",board,"storage",8192,512,["management-storage"]),
                ("remote-management",fixture,"management-https-coexist",65536,8192,["management-tools","management-storage","web-panel","serial-console","power","peripheral-manager","management-config","system-info","system-diagnostics","system-time"])):
                entry=budgets["cases"][target+"/"+case]
                self.assertEqual(sorted(select(mods,presets,profile,"generic-configurable",features=features)["selected"]),entry["selected"])
                self.assertEqual(entry["baseline"],ref[target+"/"+base])
                for k,v in entry["baseline"].items():self.assertEqual(entry["limit"][k]-v,ram if k=="diram" else flash)
