"""Partial rendering and board-verified SSD1306 host tests."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve, read_json, validate_board, generate, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT=Path(__file__).resolve().parents[1]

class RenderOledTests(unittest.TestCase):
    def test_selection(self):
        modules=load_modules();presets=load_presets(modules)
        for target in ("esp32s3","esp32p4"):
            b=read_json(ROOT/"tests/fixtures"/("oled-"+target+".json"))
            validate_board(b);board=resolve({b["id"]:b},b["id"])
            self.assertEqual(set(select(modules,presets,board,drivers=["oled-ssd1306"],features=["render-basic"])["selected"]),
                             {"display","i2c","oled-ssd1306","render-basic"})
            generic=resolve(load_registry(),target=target)
            self.assertEqual(select(modules,presets,generic,features=["render-basic"])["selected"],["display","render-basic"])
            self.assertFalse(power_sleep_supported(["power","display","render-basic"]))
            with self.assertRaises(ProfileError):
                select(modules,presets,board,drivers=["oled-ssd1306","lcd-spi"])
            b["devices"][0]["address"]=62
            with self.assertRaises(ProfileError): validate_board(b)
            b["devices"][0]["address"]=60
            b["devices"].append(dict(b["devices"][0],driver="i2c",id="other",address=61))
            with self.assertRaises(ProfileError): validate_board(b)
    def compile(self, temp, name, components, source, extra=()):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        includes=["-I"+str(temp),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components+["eg_platform"]]
        sources=[ROOT/"tests"/source]+[ROOT/"components"/c/(c+".c") for c in components]
        exe=temp/(name+(".exe" if os.name=="nt" else ""))
        subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*extra,*includes,*map(str,sources),"-o",str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
    def test_render(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.compile(Path(tmp),"render",["eg_render","eg_display","eg_capabilities","eg_events"],"render_runtime_test.c")
    def test_oled(self):
        for target in ("esp32s3","esp32p4"):
            with tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);b=read_json(ROOT/"tests/fixtures"/("oled-"+target+".json"))
                generate(resolve({b["id"]:b},b["id"]),out)
                (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                self.compile(out,"oled",["eg_oled","eg_display","eg_capabilities","eg_events","eg_i2c","eg_driver","eg_resources","eg_board"],"oled_runtime_test.c")
