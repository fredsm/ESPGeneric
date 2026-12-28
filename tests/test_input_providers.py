"""Cooperative physical input and gesture adapters."""
import copy
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve, read_json, validate_board, generate, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT=Path(__file__).resolve().parents[1]
def fixture(target,mixed=False):
    return read_json(ROOT/"tests/fixtures"/f"input-{'combined' if mixed else 'gpio'}-fixture-{target}.json")

class InputProviderTests(unittest.TestCase):
    def test_selection(self):
        modules=load_modules();presets=load_presets(modules)
        for target in ("esp32s3","esp32p4"):
            b=fixture(target);validate_board(b)
            board=resolve({b["id"]:b},b["id"])
            self.assertEqual(select(modules,presets,board)["selected"],[])
            for feat,dep in (("input-buttons","gpio"),("input-rotary","gpio"),("input-gestures","touch")):
                self.assertEqual(set(select(modules,presets,board,features=[feat])["selected"]),{"input",feat,dep})
                generic=resolve(load_registry(),target=target)
                self.assertEqual(set(select(modules,presets,generic,features=[feat])["selected"]),{"input",feat,dep})
                self.assertFalse(power_sleep_supported(["power",feat,dep,"input"]))
            mixed=fixture(target,True);validate_board(mixed)
            self.assertEqual(set(select(modules,presets,resolve({mixed["id"]:mixed},mixed["id"]),
               features=["input-buttons","input-rotary","input-gestures"],drivers=["touch-capacitive"])["selected"]),
               {"input","gpio","input-buttons","input-rotary","input-gestures","touch","i2c","touch-capacitive"})
            for field,value in (("code",0),("debounce_ms",0),("hold_ms",100),("device","phase-a")):
                bad=copy.deepcopy(b);bad["buttons"][0][field]=value
                with self.subTest(field=field),self.assertRaises(ProfileError):validate_board(bad)
            bad=copy.deepcopy(b);bad["buttons"][1]["code"]=bad["buttons"][0]["code"]
            with self.assertRaises(ProfileError):validate_board(bad)
            bad=copy.deepcopy(b);bad["encoder"]["b"]=bad["encoder"]["a"]
            with self.assertRaises(ProfileError):validate_board(bad)
            bad=copy.deepcopy(b);bad["encoder"]["transitions"]=3
            with self.assertRaises(ProfileError):validate_board(bad)
    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);b=fixture(target)
                generate(resolve({b["id"]:b},b["id"]),out)
                (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                components=["eg_buttons","eg_rotary","eg_gestures","eg_input","eg_touch","eg_gpio","eg_board","eg_driver",
                            "eg_resources","eg_events","eg_capabilities"]
                inc=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components+["eg_platform"]]
                src=[ROOT/"tests/input_providers_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
                exe=out/"providers.exe"
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*inc,*map(str,src),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
