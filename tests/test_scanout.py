"""Native RGB/DSI profile admission, host SDK mocks and size contracts."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import read_json,validate_board,resolve,load_registry,ProfileError
from tools.board_bindings import generate_bindings
from tools.build_selection import load_modules,load_presets,resolve as select,power_sleep_supported

ROOT=Path(__file__).resolve().parents[1]
class ScanoutTests(unittest.TestCase):
    def test_profiles(self):
        modules=load_modules();presets=load_presets(modules)
        budgets=read_json(ROOT/"profiles/stage-0-budgets.json")["cases"]
        for target,driver in (("esp32s3","lcd-rgb"),("esp32p4","lcd-rgb"),("esp32p4","lcd-dsi")):
            kind=driver.split("-")[1];key="lcd_"+kind;case=kind+"-fixture"
            b=read_json(ROOT/"tests/fixtures"/(case+"-"+target+".json"))
            validate_board(b);board=resolve({b["id"]:b},b["id"])
            self.assertIn("EG_BOARD_HAS_LCD_"+kind.upper()+" 1",generate_bindings(board))
            self.assertEqual(select(modules,presets,board,drivers=[driver])["selected"],["display","display-scanout",driver])
            self.assertEqual(budgets[target+"/"+case]["selected"],["display","display-scanout",driver])
            self.assertFalse(power_sleep_supported(["power","display","display-scanout",driver]))
            with self.assertRaises(ProfileError):select(modules,presets,resolve({b["id"]:b},b["id"],"f4r0"),drivers=[driver])
            with self.assertRaises(ProfileError):select(modules,presets,board,drivers=[driver,"lcd-spi"])
            t=b[key]["timing"];t["framebuffer_limit_bytes"]-=1
            with self.assertRaises(ProfileError):validate_board(b)
            t["framebuffer_limit_bytes"]+=1;t["width"]=799
            with self.assertRaises(ProfileError):validate_board(b)
            t["width"]=800
            if kind=="rgb":
                b[key]["data"][0]=b[key]["pclk"]
                with self.assertRaises(ProfileError):validate_board(b)
            else:
                b[key]["lane_mbps"]=100
                with self.assertRaises(ProfileError):validate_board(b)
        generic=resolve(load_registry(),target="esp32s3",variant_id="f8r8-octal")
        with self.assertRaises(ProfileError):select(modules,presets,generic,drivers=["lcd-dsi"])
    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_scanout","eg_lcd_rgb","eg_lcd_dsi","eg_display","eg_capabilities","eg_events","eg_resources"]
        inc=["-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components+["eg_platform","eg_board"]]
        src=[ROOT/"tests/scanout_runtime_test.c"]+[ROOT/"components"/c/(c+".c") for c in components]
        with tempfile.TemporaryDirectory() as tmp:
            exe=Path(tmp)/("scanout.exe" if os.name=="nt" else "scanout")
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",*inc,*map(str,src),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
            from tools.resource_config import adaptive_defines
            config = {"buffers": {"scanout": {"min_bytes": 0, "preferred_percent": 5,
                                               "max_bytes": 768000}}}
            header = Path(tmp) / "limits.h"
            header.write_text("\n".join(adaptive_defines(config))+"\n")
            src += [ROOT / "components/eg_resources" / name
                    for name in ("eg_resource_budget.c", "eg_resource_contract.c")]
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                            "-include",str(header),*inc,*map(str,src),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
