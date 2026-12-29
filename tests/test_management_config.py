"""Stage 8G-I opt-in configuration and local management composition gates."""
import json
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

class ManagementConfigTests(unittest.TestCase):
    def test_compositions_and_budget(self):
        modules=load_modules();presets=load_presets(modules)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text(encoding="utf-8"))
        ref=budgets["stage8_config_reference"]
        base=["system-diagnostics","system-info","system-time","management-config"]
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(modules,presets,board,mode)["selected"],[])
                self.assertEqual(select(modules,presets,board,mode,features=["management-config"])["selected"],
                    ["management","management-config"])
                self.assertEqual(sorted(select(modules,presets,board,mode,features=["management-local"])["selected"]),
                    ["management","management-config","management-local","serial-console"])
            raw=json.loads((ROOT/"tests/fixtures"/f"peripheral-services-{target}.json").read_text())
            fixture=resolve({raw["id"]:raw},raw["id"],"f4r0")
            for name,features,profile,previous,flash,ram in (
                ("management-config",base,board,"system-services",4096,256),
                ("management-config-coexist",base+["connectivity","peripheral-manager","power","storage","tool-runtime"],fixture,"system-services-coexist",4096,256),
                ("management-local",base+["management-local"],board,"system-services",32768,8192)):
                chosen=select(modules,presets,profile,"generic-configurable",features=features)["selected"]
                entry=budgets["cases"][target+"/"+name]
                self.assertEqual(entry["selected"],sorted(chosen))
                self.assertEqual(entry["baseline"],ref["measurements"][target+"/"+previous])
                self.assertEqual(entry["reference_run"],ref["run"])
                for key,v in entry["baseline"].items():
                    self.assertEqual(entry["limit"][key]-v,ram if key=="diram" else flash)
            self.assertTrue(power_sleep_supported(["power","management","management-config"]))
            self.assertFalse(power_sleep_supported(["power","management","management-config","management-local","serial-console"]))
