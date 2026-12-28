"""Motion sensors on a shared real board bus, both target definitions."""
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
DRIVERS=["sensor-lis3dh","sensor-mpu6050"]
COEXIST=DRIVERS+["sensor-sht31","sensor-bme280","sensor-bh1750"]

def fixture(target):
    return json.loads((ROOT/"tests/fixtures"/f"motion-sensors-{target}.json").read_text())

class MotionSensorsTests(unittest.TestCase):
    def test_selection(self):
        mods=load_modules();presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        for target in TARGETS:
            generic=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(mods,presets,generic,mode)["selected"],[])
                for driver in DRIVERS:
                    self.assertEqual(select(mods,presets,generic,mode,drivers=[driver])["selected"],
                                     sorted([driver,"i2c","peripheral-manager"]))
            raw=fixture(target);validate_board(raw)
            board=resolve({raw["id"]:raw},raw["id"],"f4r0")
            selected=select(mods,presets,board,"generic-configurable",drivers=COEXIST)["selected"]
            self.assertEqual(selected,sorted(COEXIST+["i2c","peripheral-manager"]))
            self.assertFalse(power_sleep_supported(selected+["power"]))
            entry=budgets["cases"][target+"/motion-sensors"]
            self.assertEqual(entry["selected"],selected)
            self.assertEqual(entry["board"],raw["id"])
            ref=budgets["stage7_motion_reference"]
            self.assertEqual(entry["baseline"],ref["measurements"][target+"/environmental-sensors"])
            self.assertEqual(entry["reference_run"],ref["run"])
            for key,base in entry["baseline"].items():
                self.assertEqual(entry["limit"][key]-base,1024 if key=="diram" else 12288)
            for i,address in enumerate((0x19,0x69)):
                b=copy.deepcopy(raw);b["devices"][i]["address"]=address;validate_board(b)
                for change in ({"address":0x28},{"peripheral":False}):
                    b=copy.deepcopy(raw);b["devices"][i].update(change)
                    with self.assertRaises(ProfileError):validate_board(b)
            b=copy.deepcopy(raw);b["devices"][-1]["address"]=0x18
            with self.assertRaises(ProfileError):validate_board(b)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_lis3dh","eg_mpu6050","eg_i2c","eg_board","eg_driver",
                    "eg_resources","eg_peripherals","eg_capabilities","eg_events"]
        for target in TARGETS:
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);b=fixture(target);generate(resolve({b["id"]:b},b["id"],"f4r0"),out)
                (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n"
                    "#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                    "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                includes=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include")
                    for c in components+["eg_platform"]]
                sources=[ROOT/"tests/motion_sensor_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
                exe=out/("motion.exe" if os.name=="nt" else "motion")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
