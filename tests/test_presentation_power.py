import copy
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import sys
import unittest
from tools.board_profiles import load_registry, resolve, read_json, validate_board, generate, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported
ROOT=Path(__file__).resolve().parents[1]

def fixture(target):
    return read_json(ROOT/"tests/fixtures"/f"presentation-pwm-fixture-{target}.json")

class PresentationPowerTests(unittest.TestCase):
    def test_selection(self):
        modules=load_modules();presets=load_presets(modules)
        budgets=read_json(ROOT/"profiles/stage-0-budgets.json")["cases"]
        help_text=subprocess.check_output([sys.executable,"-m","tools.verify_stage0","--help"],cwd=ROOT,text=True)
        self.assertIn("presentation-coordinated",help_text)
        self.assertIn("presentation-pwm-fixture",help_text)
        for target in ("esp32s3","esp32p4"):
            b=fixture(target);validate_board(b)
            board=resolve({b["id"]:b},b["id"])
            selected=select(modules,presets,board,"generic-configurable",
                drivers=["backlight-pwm","lcd-spi","touch-capacitive"])["selected"]
            self.assertEqual(sorted(selected),budgets[target+"/presentation-pwm-fixture"]["selected"])
            self.assertTrue(power_sleep_supported(selected))
            self.assertFalse(power_sleep_supported([*selected,"input"]))
            self.assertFalse(power_sleep_supported([*selected,"lcd-rgb"]))
            generic=resolve(load_registry(),target=target)
            self.assertEqual(sorted(select(modules,presets,generic,features=["presentation-power"])["selected"]),
                budgets[target+"/presentation-coordinated"]["selected"])
            with self.assertRaises(ProfileError):
                select(modules,presets,generic,drivers=["backlight-pwm"])
            bad=copy.deepcopy(b);bad["devices"][-1]["initial"]=1-b["devices"][-1]["initial"]
            with self.assertRaises(ProfileError):
                select(modules,presets,resolve({bad["id"]:bad},bad["id"]),drivers=["backlight-pwm"])
    def test_stage5_closure(self):
        catalog=read_json(ROOT/"profiles/stage-0-budgets.json")
        reference=catalog["stage5_presentation_reference"]
        budgets=catalog["cases"]
        self.assertEqual(reference["run"],52296231033)
        stage5_cases={key for key,entry in budgets.items()
            if {"display","touch","input"} & set(entry["selected"]) and "ui-manager" not in entry["selected"] and "peripheral-manager" not in entry["selected"]}
        self.assertEqual(stage5_cases-set(reference["measurements"]),
                         {"esp32s3/presentation-full-fixture","esp32p4/presentation-full-fixture"})
        self.assertEqual(len(reference["measurements"]),35)
        for key,actual in reference["measurements"].items():
            self.assertEqual(set(actual),{"bin","image","diram"})
            for metric,value in actual.items():
                self.assertGreater(value,0)
                self.assertLessEqual(value,budgets[key]["limit"][metric])
        help_text=subprocess.check_output([sys.executable,"-m","tools.verify_stage0","--help"],cwd=ROOT,text=True)
        self.assertIn("presentation-full-fixture",help_text)
        modules=load_modules();presets=load_presets(modules)
        for target,lcd in (("esp32s3","lcd-rgb"),("esp32p4","lcd-dsi")):
            b=read_json(ROOT/"tests/fixtures"/f"presentation-full-fixture-{target}.json")
            validate_board(b)
            board=resolve({b["id"]:b},b["id"])
            selection=select(modules,presets,board,"generic-configurable",
                drivers=["backlight-pwm",lcd,"touch-capacitive"],
                features=["input-gestures","render-basic"])
            entry=budgets[target+"/presentation-full-fixture"]
            self.assertEqual(sorted(selection["selected"]),entry["selected"])
            self.assertEqual(entry["board"],b["id"])
            self.assertEqual(entry["variant"],board["memory"]["id"])
            self.assertFalse(power_sleep_supported(selection["selected"]))
            self.assertEqual(entry["baseline"],reference["measurements"][target+"/touch-display-fixture"])
            for metric in ("bin","image","diram"):
                self.assertEqual(entry["limit"][metric]-entry["baseline"][metric],
                                 6144 if metric=="diram" else 49152)
    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);b=fixture(target)
                generate(resolve({b["id"]:b},b["id"]),out)
                maximum=240 if target=="esp32s3" else 360
                (out/"sdkconfig.h").write_text(f"#pragma once\n#define CONFIG_IDF_TARGET_{target.upper()} 1\n"
                    f"#define CONFIG_PM_ENABLE 1\n#define CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ {maximum}\n"
                    "#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                components=["eg_presentation","eg_backlight_pwm","eg_display","eg_touch","eg_power","eg_config",
                    "eg_board","eg_driver","eg_resources","eg_events","eg_capabilities"]
                includes=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include")
                    for c in components+["eg_system","eg_platform"]]
                src=[ROOT/"tests/presentation_power_test.c",ROOT/"tests/power_pm_stub.c"]+[
                    ROOT/"components"/c/(c+".c") for c in components]+[
                    ROOT/"components/eg_config/eg_presentation_config.c",ROOT/"components/eg_config/eg_presentation_config_store.c"]
                exe=out/"power.exe"
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*includes,*map(str,src),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
