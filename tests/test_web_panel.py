"""Optional panel content, composition and physical provisioning regressions."""
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

class WebPanelTests(unittest.TestCase):
    def test_browser_frames(self):
        node=shutil.which("node")
        if not node:self.skipTest("Node.js is not installed (browser harness only)")
        subprocess.run([node,str(ROOT/"tests/web_panel_browser_test.js"),
            str(ROOT/"components/eg_web_panel/panel.html")],check=True)

    def test_ota_page(self):
        p=ROOT/"components/eg_web_panel"
        html=(p/"panel_ota.html").read_text(encoding="utf-8")
        orig=(p/"panel.html").read_text(encoding="utf-8")
        script=html.split("<script>",1)[1].split("</script>",1)[0]
        fingerprint=base64.b64encode(hashlib.sha256(script.encode()).digest()).decode()
        self.assertIn("sha256-"+fingerprint,(p/"eg_web_panel.c").read_text())
        self.assertEqual(set(re.findall(r'data-op="(\d+)"',html)),{"1","2","3","4","6","8","10","11","12","22"})
        self.assertLessEqual(len(html.encode())-len(orig.encode()),1024)
        self.assertEqual(script.count('fetch("/api/v1"'),1)
        self.assertNotRegex(html,r"localStorage|sessionStorage|document\.cookie|innerHTML|setInterval|https?://")
        node=shutil.which("node")
        if node:subprocess.run([node,str(ROOT/"tests/web_panel_browser_test.js"),str(p/"panel_ota.html")],check=True)

    def test_flash_page(self):
        p=ROOT/"components/eg_web_panel"
        html=(p/"panel.html").read_text(encoding="utf-8")
        script=html.split("<script>",1)[1].split("</script>",1)[0]
        fingerprint=base64.b64encode(hashlib.sha256(script.encode()).digest()).decode()
        self.assertIn("sha256-"+fingerprint,(p/"eg_web_panel.c").read_text())
        self.assertLessEqual(len(html.encode()),8192)
        self.assertEqual(set(re.findall(r'data-op="(\d+)"',html)),{"1","2","3","4","6","8","10","11","12"})
        self.assertNotRegex(html,r"localStorage|sessionStorage|document\.cookie|innerHTML|setInterval|https?://")
        self.assertEqual(script.count('fetch("/api/v1"'),1)
        self.assertIn('credentials:"omit"',script)
        self.assertIn('redirect:"error"',script)
        self.assertIn('type="password"',html)
        self.assertIn("eg_server_https_start_route",(p/"eg_web_panel.c").read_text())
    def test_compositions(self):
        mods=load_modules();presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        ref=budgets["stage8_panel_reference"]["measurements"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            fixture=json.loads((ROOT/"tests/fixtures"/f"peripheral-services-{target}.json").read_text())
            fixture=resolve({fixture["id"]:fixture},fixture["id"],"f4r0")
            base=["web-panel","management-config","system-info","system-diagnostics","system-time"]
            coexist=base+["power","storage","tool-runtime","peripheral-manager"]
            for case,profile,features,reference,flash,ram in (
                ("web-panel",board,base,"management-https",12288,256),
                ("web-panel-coexist",fixture,coexist,"management-https-coexist",12288,256),
                ("web-panel-console",fixture,coexist+["tool-console"],"management-https-coexist",49152,8192)):
                selection=select(mods,presets,profile,"generic-configurable",features=features)
                entry=budgets["cases"][target+"/"+case]
                self.assertEqual(sorted(selection["selected"]),entry["selected"])
                self.assertEqual(entry["baseline"],ref[target+"/"+reference])
                for k,v in entry["baseline"].items():self.assertEqual(entry["limit"][k]-v,ram if k=="diram" else flash)
                self.assertNotIn("display",selection["selected"])
                self.assertEqual("serial-console" in selection["selected"],case=="web-panel-console")
            self.assertTrue(power_sleep_supported(select(mods,presets,fixture,"generic-configurable",features=coexist)["selected"]))
            self.assertNotIn("web-panel",select(mods,presets,board,"generic-configurable",features=["management-https"])["selected"])
    def test_console_lifecycle(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_web_panel","eg_management_http","eg_management_https","eg_network","eg_connectivity",
            "eg_management","eg_management_api","eg_management_auth","eg_config","eg_capabilities","eg_events","eg_platform"]
        includes=["-I"+str(ROOT/"tests"/p) for p in ("http_stubs","auth_stubs","network_stubs","stubs")]+[
            "-I"+str(ROOT/"components"/c/"include") for c in components]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("console.exe" if os.name=="nt" else "console")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target.upper()+"=1",
                    *includes,str(ROOT/"tests/web_panel_console_test.c"),str(ROOT/"components/eg_web_panel/eg_panel_console.c"),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True,capture_output=True)
