"""Native ADC/PWM/PCNT with real board bindings and existing provider coexistence."""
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

DRIVERS=["adc-native","pulse-native","pwm-native"]
COEXIST=DRIVERS+["battery-adc","backlight-pwm","lcd-spi","touch-capacitive"]
TARGETS=("esp32s3","esp32p4")
def fixture(target):
    return json.loads((ROOT/"tests/fixtures"/f"native-peripheral-coexist-{target}.json").read_text())

class NativePeripheralTests(unittest.TestCase):
    def test_selection(self):
        mods=load_modules();presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())["cases"]
        for target in TARGETS:
            generic=resolve(load_registry(),target=target)
            for driver in DRIVERS:
                self.assertEqual(sorted(select(mods,presets,generic,"generic-configurable",drivers=[driver])["selected"]),
                                 sorted([driver,"peripheral-manager"]))
            b=fixture(target);validate_board(b)
            board=resolve({b["id"]:b},b["id"],"f4r0")
            chosen=select(mods,presets,board,"generic-configurable",drivers=COEXIST)["selected"]
            self.assertFalse(power_sleep_supported(chosen))
            self.assertEqual(sorted(chosen),budgets[target+"/native-peripheral-coexist"]["selected"])
            self.assertEqual(sorted(select(mods,presets,generic,"generic-configurable",drivers=DRIVERS)["selected"]),
                             budgets[target+"/native-peripherals"]["selected"])
            for index,change in [(2,{"peripheral":False}),(2,{"pin":14}),(3,{"pwm_slot":0}),
                                  (3,{"frequency_hz":20001}),(3,{"initial":0}),(4,{"window_ms":0})]:
                bad=copy.deepcopy(b);bad["devices"][index].update(change)
                with self.assertRaises(ProfileError):validate_board(bad)
            bad=copy.deepcopy(b);duplicate=dict(bad["devices"][3],id="extra",pin=bad["battery_adc"]["external_pin"])
            bad["devices"].append(duplicate)
            with self.assertRaises(ProfileError):validate_board(bad)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_adc_native","eg_pwm_native","eg_pulse_native","eg_battery_adc","eg_backlight_pwm",
                    "eg_board","eg_driver","eg_resources","eg_peripherals","eg_capabilities"]
        for target in TARGETS:
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);b=fixture(target);generate(resolve({b["id"]:b},b["id"],"f4r0"),out)
                (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n"
                    "#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                    "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                includes=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include")
                    for c in components+["eg_platform","eg_battery","eg_presentation","eg_power","eg_display","eg_touch","eg_events","eg_config"]]
                sources=[ROOT/"tests/native_peripheral_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
                exe=out/("native.exe" if os.name=="nt" else "native")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
