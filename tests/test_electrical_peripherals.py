"""Electrical peripherals, shared I2C and dedicated open-drain GPIO."""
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

TARGETS=("esp32s3","esp32p4")
DRIVERS=["gpio-mcp23017","sensor-ina219","sensor-ds18b20"]
COEXIST=DRIVERS+["sensor-bh1750","sensor-bme280","sensor-lis3dh","sensor-mpu6050","sensor-sht31"]

def fixture(target):
    return json.loads((ROOT/"tests/fixtures"/f"electrical-peripherals-{target}.json").read_text())

class ElectricalPeripheralsTests(unittest.TestCase):
    def test_selection(self):
        mods=load_modules(); presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        for target in TARGETS:
            generic=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(mods,presets,generic,mode)["selected"],[])
                for driver in DRIVERS:
                    transport="onewire-native" if driver=="sensor-ds18b20" else "i2c"
                    self.assertEqual(sorted(select(mods,presets,generic,mode,drivers=[driver])["selected"]),
                                     sorted([driver,transport,"peripheral-manager"]))
                self.assertEqual(select(mods,presets,generic,mode,drivers=["onewire-native"])["selected"],["onewire-native"])
                self.assertFalse(power_sleep_supported(["onewire-native","power"]))
            raw=fixture(target);validate_board(raw)
            board=resolve({raw["id"]:raw},raw["id"],"f4r0")
            chosen=select(mods,presets,board,"generic-configurable",drivers=COEXIST)["selected"]
            self.assertEqual(sorted(chosen),sorted(COEXIST+["i2c","onewire-native","peripheral-manager"]))
            self.assertFalse(power_sleep_supported(chosen+["power"]))
            entry=budgets["cases"][target+"/electrical-peripherals"]
            self.assertEqual(entry["selected"],sorted(chosen))
            self.assertEqual(entry["board"],raw["id"])
            for idx, changes in [(-3,[{"address":64},{"address":80},{"shunt_milliohms":0},{"shunt_milliohms":1.5},{"peripheral":False}]),
                                 (-2,[{"address":40},{"input_mask":514},{"initial_mask":1},{"output_mask":True},{"peripheral":False}]),
                                 (-1,[{"initial":0},{"active_low":True},{"pull":"up"},{"pin":7},{"peripheral":False}])]:
                for change in changes:
                    with self.subTest(target=target,change=change):
                        bad=copy.deepcopy(raw);bad["devices"][idx].update(change)
                        with self.assertRaises(ProfileError):validate_board(bad)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_ina219","eg_mcp23017","eg_ds18b20","eg_onewire","eg_i2c","eg_board",
                    "eg_driver","eg_resources","eg_peripherals","eg_capabilities","eg_events"]
        for target in TARGETS:
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);b=fixture(target);generate(resolve({b["id"]:b},b["id"],"f4r0"),out)
                (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n"
                    "#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                    "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                includes=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include")
                    for c in components+["eg_platform"]]
                sources=[ROOT/"tests/electrical_peripheral_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
                exe=out/("electrical.exe" if os.name=="nt" else "electrical")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
