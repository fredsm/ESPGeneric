"""Dedicated LCD bulk routing and native SPI/QSPI fault-contract tests."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve, validate_board, ProfileError, generate
from tools.board_bindings import CONSOLE_PINS, generate_bindings
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT = Path(__file__).resolve().parents[1]


def fixture(target, quad=False):
    b=load_registry()["generic-"+target]
    b.update(schema_version=2, id="lcd-fixture-"+target, name="Synthetic LCD CI only - do not flash", routing_verified=True,
             identity=dict(manufacturer="Test only", model="Synthetic LCD", revision="1"),
             routing_reference="Synthetic compile fixture, not a physical board",
             reserved_pins=sorted(CONSOLE_PINS[target]), assignable_pins=list(range(1,9)),
             input_only_pins=[], interfaces=[], devices=[])
    b["lcd_spi"]=dict(panel="qspi-dcs" if quad else "st7789",transport="qspi" if quad else "spi",
        instance=1,rate=10000000,width=800 if quad else 240,height=480 if quad else 240,
        x_offset=0,y_offset=0,madctl=8,invert=False,
        pins=dict(sclk=1,d0=2,d1=3 if quad else None,d2=4 if quad else None,d3=5 if quad else None,
                  cs=6,dc=None if quad else 7,reset=8),
        init=[dict(command=81,data=[64],delay_ms=1)] if quad else [])
    return b


class LcdSpiTests(unittest.TestCase):
    def test_binding_selection_and_generated_table(self):
        modules=load_modules(); presets=load_presets(modules)
        for target in ("esp32s3","esp32p4"):
            for quad in (False,True):
                b=fixture(target,quad);validate_board(b)
                if quad:
                    import json
                    self.assertEqual(b,json.loads((ROOT/"tests/fixtures"/("lcd-"+target+".json")).read_text()))
                selection=resolve({b["id"]:b},b["id"])
                generated=generate_bindings(selection)
                self.assertIn("EG_BOARD_HAS_LCD_SPI 1",generated)
                self.assertIn("EG_BOARD_LCD_QSPI_DCS" if quad else "EG_BOARD_LCD_ST7789",generated)
                self.assertEqual(select(modules,presets,selection,drivers=["lcd-spi"])["selected"],["display","lcd-spi"])
                self.assertFalse(power_sleep_supported(["power","display","lcd-spi"]))
                b["interfaces"]=[dict(id="conflict",kind="spi",instance=1,pins=dict(sclk=3,mosi=4,miso=None),rate=1000000)]
                with self.assertRaises(ProfileError):validate_board(b)
                b["interfaces"]=[];b["lcd_spi"]["pins"]["cs"]=1
                with self.assertRaises(ProfileError):validate_board(b)
                b["lcd_spi"]["pins"]["cs"]=6;b["lcd_spi"]["width"]=65535
                with self.assertRaises(ProfileError):validate_board(b)
            b=fixture(target,True);b["lcd_spi"]["init"]=[]
            with self.assertRaises(ProfileError):validate_board(b)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"))
        self.assertIsNotNone(cc)
        components=["eg_lcd_spi","eg_display","eg_resources","eg_capabilities","eg_events","eg_board","eg_platform"]
        includes=["-I"+str(ROOT/"tests/stubs")]+["-I"+str(ROOT/"components"/c/"include") for c in components]
        sources=[ROOT/"tests/lcd_spi_runtime_test.c"]+[ROOT/"components"/c/(c+".c") for c in components[:5]]
        with tempfile.TemporaryDirectory() as tmp:
            binary=Path(tmp)/("lcd.exe" if os.name=="nt" else "lcd")
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DESP_ERR_TIMEOUT=0x107",*includes,*map(str,sources),"-o",str(binary)],check=True)
            subprocess.run([str(binary)],check=True)
