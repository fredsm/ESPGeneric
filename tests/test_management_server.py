"""Stage 8M-O optional HTTP/HTTPS server, ownership and size gates."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

class ManagementServerTests(unittest.TestCase):
    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_management_http","eg_management_https","eg_network","eg_connectivity",
            "eg_management","eg_management_api","eg_management_auth","eg_config","eg_capabilities","eg_events","eg_platform"]
        includes=["-I"+str(ROOT/"tests"/p) for p in ("http_stubs","auth_stubs","network_stubs","stubs")]+[
            "-I"+str(ROOT/"components"/c/"include") for c in components]
        sources=["eg_management_http/eg_server.c","eg_management_https/eg_https_exchange.c"]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/("server.exe" if os.name=="nt" else "server")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target.upper()+"=1",
                    *includes,str(ROOT/"tests/management_server_test.c"),*[str(ROOT/"components"/p) for p in sources],"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)

    def test_compositions(self):
        modules=load_modules();presets=load_presets(modules)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text(encoding="utf-8"))
        ref=budgets["stage8_server_reference"]
        base=["management-https","management-config","system-diagnostics","system-info","system-time"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(modules,presets,board,mode)["selected"],[])
                self.assertEqual(sorted(select(modules,presets,board,mode,features=["management-http"])["selected"]),
                    ["connectivity","management","management-api","management-http","network"])
                self.assertEqual(sorted(select(modules,presets,board,mode,features=["management-https"])["selected"]),
                    ["connectivity","management","management-api","management-auth","management-http","management-https","network"])
            raw=json.loads((ROOT/"tests/fixtures"/f"peripheral-services-{target}.json").read_text())
            fixture=resolve({raw["id"]:raw},raw["id"],"f4r0")
            for case,features,profile,flash,ram in (
                ("management-http",["management-http"],board,49152,2048),
                ("management-https",base,board,393216,8192),
                ("management-https-coexist",base+["power","storage","tool-runtime","peripheral-manager"],fixture,458752,16384)):
                entry=budgets["cases"][target+"/"+case]
                self.assertEqual(entry["selected"],sorted(select(modules,presets,profile,"generic-configurable",features=features)["selected"]))
                self.assertEqual(entry["baseline"],ref["measurements"][target+"/network"])
                for k,v in entry["baseline"].items():
                    self.assertEqual(entry["limit"][k]-v,ram if k=="diram" else flash)
            self.assertTrue(power_sleep_supported(["power","connectivity","network","management","management-api","management-auth","management-http","management-https"]))
