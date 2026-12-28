"""RTC and receive-only GNSS on both target board definitions."""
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
DRIVERS=["gnss-nmea","rtc-ds3231"]
COEXIST=DRIVERS+["gpio-mcp23017","sensor-bh1750","sensor-bme280","sensor-ds18b20","sensor-ina219","sensor-lis3dh","sensor-mpu6050","sensor-sht31"]

def fixture(target):
    return json.loads((ROOT/"tests/fixtures"/f"rtc-gnss-{target}.json").read_text())

class RtcGnssTests(unittest.TestCase):
    def test_selection(self):
        mods=load_modules();presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        for target in TARGETS:
            generic=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(mods,presets,generic,mode)["selected"],[])
                for driver,transport in zip(DRIVERS,("uart","i2c")):
                    chosen=select(mods,presets,generic,mode,drivers=[driver])["selected"]
                    self.assertEqual(sorted(chosen),sorted([driver,transport,"peripheral-manager"]))
                    self.assertFalse(power_sleep_supported(chosen+["power"]))
            raw=fixture(target);validate_board(raw)
            board=resolve({raw["id"]:raw},raw["id"],"f4r0")
            chosen=select(mods,presets,board,"generic-configurable",drivers=COEXIST)["selected"]
            self.assertEqual(sorted(chosen),sorted(COEXIST+["i2c","uart","onewire-native","peripheral-manager"]))
            entry=budgets["cases"][target+"/rtc-gnss"]
            self.assertEqual(entry["selected"],sorted(chosen))
            ref=budgets["stage7_rtc_gnss_reference"]
            self.assertEqual(entry["baseline"],ref["measurements"][target+"/electrical-peripherals"])
            self.assertEqual(entry["reference_run"],ref["run"])
            for key,base in entry["baseline"].items():
                self.assertEqual(entry["limit"][key]-base,4096 if key=="diram" else 32768)
            for idx,changes in [(-2,[{"address":105},{"address":64},{"peripheral":False}]),
                                (-1,[{"kind":"i2c"},{"peripheral":False}])]:
                for change in changes:
                    bad=copy.deepcopy(raw);bad["devices"][idx].update(change)
                    with self.assertRaises(ProfileError):validate_board(bad)
            for change in [{"rate":1200},{"rate":230400},{"instance":0},{"pins":{"tx":5,"rx":4}},
                           {"pins":{"tx":5,"rx":None}},{"pins":{"tx":None,"rx":7}}]:
                bad=copy.deepcopy(raw);bad["interfaces"][-1].update(change)
                with self.assertRaises(ProfileError):validate_board(bad)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_ds3231","eg_gnss","eg_uart","eg_i2c","eg_board","eg_driver","eg_resources",
                    "eg_peripherals","eg_capabilities","eg_events"]
        for target in TARGETS:
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);b=fixture(target);generate(resolve({b["id"]:b},b["id"],"f4r0"),out)
                (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n"
                    "#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                    "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n#define CONFIG_ESP_CONSOLE_UART_NUM 0\n")
                includes=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include")
                    for c in components+["eg_platform"]]
                sources=[ROOT/"tests/rtc_gnss_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
                exe=out/("rtc_gnss.exe" if os.name=="nt" else "rtc_gnss")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DESP_ERR_TIMEOUT=0x107",
                    *includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
