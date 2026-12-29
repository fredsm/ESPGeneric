"""Stage 7 power coordination, catalog isolation and bounded reference tools."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, generate, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

TARGETS=("esp32s3","esp32p4")
DRIVERS=["gnss-nmea","rtc-ds3231","gpio","gpio-mcp23017","sensor-bh1750","sensor-bme280","sensor-ds18b20","sensor-ina219","sensor-lis3dh","sensor-mpu6050","sensor-sht31"]
FEATURES=["peripheral-power","peripheral-tools"]
def fixture(target):
    return json.loads((ROOT/"tests/fixtures"/f"peripheral-tools-{target}.json").read_text())

class PeripheralToolsTests(unittest.TestCase):
    def test_selection(self):
        mods=load_modules();presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        for target in TARGETS:
            generic=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(mods,presets,generic,mode)["selected"],[])
                for feature,expected in [
                    ("peripheral-power",["peripheral-power","peripheral-manager","power"]),
                    ("peripheral-diagnostics",["peripheral-manager","peripheral-diagnostics"]),
                    ("peripheral-tools",["peripheral-tools","reference-tools","addon-manager","tool-runtime","peripheral-manager","peripheral-diagnostics"])]:
                    self.assertEqual(sorted(select(mods,presets,generic,mode,features=[feature])["selected"]),sorted(expected))
            raw=fixture(target);board=resolve({raw["id"]:raw},raw["id"],"f4r0")
            chosen=select(mods,presets,board,"generic-configurable",features=FEATURES,drivers=DRIVERS)["selected"]
            self.assertTrue(power_sleep_supported(chosen))
            self.assertFalse(power_sleep_supported([x for x in chosen if x!="peripheral-power"]))
            self.assertFalse(power_sleep_supported(chosen+["serial-console"]))
            self.assertFalse(power_sleep_supported(chosen+["future"]))
            entry=budgets["cases"][target+"/peripheral-tools"]
            self.assertEqual(entry["selected"],sorted(chosen))
            ref=budgets["stage7_tools_reference"]
            self.assertEqual(entry["baseline"],ref["measurements"][target+"/rtc-gnss"])
            for key,base in entry["baseline"].items():
                self.assertEqual(entry["limit"][key]-base,
                    (12288 if key=="diram" else 47104) if target=="esp32p4" else (10240 if key=="diram" else 40960))

    def test_closure_compositions(self):
        mods=load_modules();presets=load_presets(mods)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        for target in TARGETS:
            board=resolve(load_registry(),target=target)
            status=select(mods,presets,board,"generic-configurable",features=["peripheral-tools"])["selected"]
            self.assertEqual(sorted(status),budgets["cases"][target+"/peripheral-status-only"]["selected"])
            self.assertFalse(set(status)&{"power","gpio","uart","i2c","display","serial-console","ui-manager"})
            raw=json.loads((ROOT/"tests/fixtures"/f"native-peripheral-coexist-{target}.json").read_text())
            board=resolve({raw["id"]:raw},raw["id"],"f4r0")
            chosen=select(mods,presets,board,"generic-configurable",features=FEATURES,
                drivers=["adc-native","pulse-native","pwm-native","battery-adc","backlight-pwm","lcd-spi","touch-capacitive"])["selected"]
            self.assertEqual(sorted(chosen),budgets["cases"][target+"/peripheral-tools-coexist"]["selected"])
            self.assertTrue(power_sleep_supported(chosen))
            self.assertFalse(power_sleep_supported([x for x in chosen if x!="peripheral-power"]))
            self.assertFalse(power_sleep_supported([x for x in chosen if x!="presentation-power"]))
            self.assertFalse(power_sleep_supported(chosen+["ui-input"]))
            # S3 and P4 retain the same independent flags and no mandatory UI.
            self.assertNotIn("ui-manager",chosen)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_peripheral_tools","eg_peripheral_diagnostics","eg_peripheral_power","eg_reference_tools",
                    "eg_tools","eg_ina219","eg_mcp23017","eg_gnss","eg_gpio","eg_uart","eg_i2c","eg_board","eg_driver",
                    "eg_resources","eg_peripherals","eg_capabilities","eg_events"]
        for target in TARGETS:
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);raw=fixture(target);generate(resolve({raw["id"]:raw},raw["id"],"f4r0"),out)
                (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n"
                    "#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                    "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n#define CONFIG_ESP_CONSOLE_UART_NUM 0\n")
                (out/"eg_features_generated.h").write_text("#define EG_BUILD_HAS_SENSOR_INA219 1\n#define EG_BUILD_HAS_GPIO_MCP23017 1\n"
                    "#define EG_BUILD_HAS_GNSS_NMEA 1\n#define EG_BUILD_HAS_GPIO 1\n#define EG_BUILD_HAS_I2C 1\n")
                includes=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include")
                    for c in components+["eg_platform","eg_power","eg_addons","eg_memory","eg_config"]]
                sources=[ROOT/"tests/peripheral_tools_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
                exe=out/("peripheral_tools.exe" if os.name=="nt" else "peripheral_tools")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DESP_ERR_TIMEOUT=0x107",
                    *includes,*map(str,sources),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
                all_components=["eg_adc_native","eg_pulse_native","eg_sht31","eg_bme280","eg_bh1750","eg_lis3dh",
                                "eg_mpu6050","eg_ds18b20","eg_onewire"]
                extra=["-I"+str(ROOT/"components"/c/"include") for c in all_components]
                header=out/"eg_features_generated.h"
                header.write_text(header.read_text()+"".join("#define EG_BUILD_HAS_"+d.upper().replace("-","_")+" 1\n"
                    for d in ("adc-native","pulse-native","sensor-sht31","sensor-bme280","sensor-bh1750","sensor-lis3dh","sensor-mpu6050","sensor-ds18b20")))
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*includes,*extra,"-c",
                    str(ROOT/"components/eg_peripheral_tools/eg_peripheral_tools.c"),"-o",str(out/"all.o")],check=True)
                # Compile status-only composition without pulling any provider header or implementation.
                (out/"eg_features_generated.h").write_text("")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*includes,"-c",
                    str(ROOT/"components/eg_peripheral_tools/eg_peripheral_tools.c"),"-o",str(out/"status.o")],check=True)
