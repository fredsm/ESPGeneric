"""Optional Stage 7 catalog, native board binding and lifecycle regressions."""
import copy
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, ProfileError, generate, load_registry, resolve, validate_board
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

TARGETS = ("esp32s3", "esp32p4")

def fixture(target):
    return json.loads((ROOT / "tests/fixtures" / ("peripheral-services-" + target + ".json")).read_text())

class PeripheralTests(unittest.TestCase):
    def test_selection_and_marker(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        for target in TARGETS:
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode, features=["peripheral-manager"])["selected"],
                                 ["peripheral-manager"])
            raw = fixture(target); validate_board(raw)
            selected = resolve({raw["id"]:raw}, raw["id"], "f4r0")
            composition = select(modules, presets, selected, "generic-configurable",
                                 features=["power","storage","connectivity","tool-runtime","peripheral-manager"])
            expected = ["connectivity","peripheral-manager","power","storage","tool-runtime"]
            self.assertEqual(composition["selected"], expected)
            self.assertTrue(power_sleep_supported(expected))
            self.assertFalse(power_sleep_supported([*expected,"reference-tools"]))
            invalid = copy.deepcopy(raw);invalid["devices"][0]["peripheral"]=1
            with self.assertRaises(ProfileError):validate_board(invalid)
            with tempfile.TemporaryDirectory() as tmp:
                generate(selected,Path(tmp))
                header=(Path(tmp)/"eg_board_bindings_generated.h").read_text()
                self.assertEqual(header.count(".peripheral = true"),3)
                self.assertNotIn(".peripheral",next(line for line in header.splitlines() if '.id = "legacy"' in line))

    def test_size_gates(self):
        d=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        ref=d["stage7_foundation_reference"]
        for target in TARGETS:
            for case,base,growth,ram in (("peripheral-manager","minimal",8192,512),
                                         ("peripheral-services","tool-services",12288,1024)):
                e=d["cases"][target+"/"+case]
                self.assertEqual(e["baseline"],ref["measurements"][target+"/"+base])
                self.assertEqual(e["reference_run"],ref["run"])
                for k,v in e["baseline"].items():
                    self.assertEqual(e["limit"][k]-v,ram if k=="diram" else growth)
                self.assertNotIn("display",e["selected"])
                self.assertNotIn("serial-console",e["selected"])

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"))
        self.assertIsNotNone(cc)
        components=["eg_peripherals","eg_board","eg_platform","eg_capabilities","eg_resources","eg_events","eg_driver"]
        for target in TARGETS:
            for bound in (False,True):
                with self.subTest(target=target,bound=bound), tempfile.TemporaryDirectory() as tmp:
                    out=Path(tmp)
                    raw=fixture(target) if bound else load_registry()["generic-"+target]
                    generate(resolve({raw["id"]:raw},raw["id"],"f4r0"),out)
                    (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                    binary=out/("peripheral.exe" if os.name=="nt" else "peripheral")
                    sources=[ROOT/"tests/peripherals_test.c"]+[ROOT/"components"/c/(c+".c") for c in components if c!="eg_platform"]
                    includes=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components]
                    subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",f"-DTEST_BOUND={int(bound)}",
                                    "-DCONFIG_IDF_TARGET_"+target.upper()+"=1",*includes,*map(str,sources),"-o",str(binary)],check=True)
                    subprocess.run([str(binary)],check=True)
