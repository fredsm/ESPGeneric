"""Native touch selection, calibration and real transport wrapper host tests."""
import copy
from pathlib import Path
import subprocess
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve, read_json, validate_board, generate, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT=Path(__file__).resolve().parents[1]
def fixture(target, spi):
    return read_json(ROOT/"tests/fixtures"/(("touch-spi-fixture-" if spi else "touch-cap-fixture-")+target+".json"))

class NativeTouchTests(unittest.TestCase):
    def test_selection(self):
        modules=load_modules();presets=load_presets(modules)
        for target in ("esp32s3","esp32p4"):
            for spi in (False,True):
                b=fixture(target,spi);driver=b["devices"][0]["driver"]
                validate_board(b);board=resolve({b["id"]:b},b["id"])
                self.assertEqual(select(modules,presets,board)["selected"],[])
                self.assertEqual(set(select(modules,presets,board,drivers=[driver])["selected"]),
                                 {"touch",driver,"spi" if spi else "i2c"})
                self.assertFalse(power_sleep_supported(["power","touch",driver]))
                with self.assertRaises(ProfileError):
                    select(modules,presets,board,drivers=["touch-capacitive","touch-xpt2046"])
                with self.assertRaises(ProfileError):
                    select(modules,presets,board,drivers=["touch-capacitive" if spi else "touch-xpt2046"])
                for key,value in (("x_max",100),("width",0),("swap_xy",1),("device","other"),("pressure_min",0 if spi else 1)):
                    bad=copy.deepcopy(b);bad["touch"][key]=value
                    with self.subTest(key=key),self.assertRaises(ProfileError):validate_board(bad)
                bad=copy.deepcopy(b);del bad["touch"]
                with self.assertRaises(ProfileError):validate_board(bad)
                bad=copy.deepcopy(b);bad["devices"].append(dict(bad["devices"][0],id="extra",driver="spi" if spi else "i2c",
                    **({"cs":5} if spi else {"address":0x40})))
                with self.assertRaises(ProfileError):validate_board(bad)
                bad=copy.deepcopy(b);bad["devices"][0]["mode" if spi else "address"]=3 if spi else 0x40
                with self.assertRaises(ProfileError):validate_board(bad)
                generic=resolve(load_registry(),target=target)
                self.assertIn(driver,select(modules,presets,generic,drivers=[driver])["selected"])
    def test_mixed_display(self):
        modules=load_modules();presets=load_presets(modules)
        for target,display in (("esp32s3","rgb"),("esp32p4","dsi")):
            b=read_json(ROOT/"tests/fixtures"/f"touch-display-fixture-{target}.json")
            validate_board(b);board=resolve({b["id"]:b},b["id"])
            self.assertEqual(set(select(modules,presets,board,drivers=["touch-capacitive","lcd-"+display])["selected"]),
                             {"display","display-scanout","i2c","lcd-"+display,"touch","touch-capacitive"})
            b["touch"]["width"]=799
            validate_board(b)
            with self.assertRaises(ProfileError):
                select(modules,presets,resolve({b["id"]:b},b["id"]),drivers=["touch-capacitive","lcd-"+display])
    def test_runtime(self):
        for target in ("esp32s3","esp32p4"):
            for spi in (False,True):
                with self.subTest(target=target,spi=spi),tempfile.TemporaryDirectory() as tmp:
                    out=Path(tmp);b=fixture(target,spi)
                    generate(resolve({b["id"]:b},b["id"]),out)
                    (out/"sdkconfig.h").write_text("#pragma once\n#define CONFIG_IDF_TARGET_"+target.upper()+" 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                    components=["eg_touch_spi" if spi else "eg_touch_i2c","eg_spi" if spi else "eg_i2c",
                                "eg_touch","eg_capabilities","eg_events","eg_driver","eg_resources","eg_board"]
                    # Reuse the existing host compiler contract, including extra transform source.
                    import os,shutil
                    cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
                    inc=["-I"+str(out),"-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components+["eg_platform"]]
                    sources=[ROOT/"tests/touch_runtime_test.c",ROOT/"components/eg_touch/eg_touch_transform.c"]+[ROOT/"components"/c/(c+".c") for c in components]
                    exe=out/"touch-test.exe"
                    subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",f"-DTEST_SPI={int(spi)}",
                                    f"-DTEST_GT={int(target=='esp32p4' and not spi)}","-DESP_ERR_TIMEOUT=0x107",*inc,*map(str,sources),"-o",str(exe)],check=True)
                    subprocess.run([str(exe)],check=True)
