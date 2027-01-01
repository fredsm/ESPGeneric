"""Phase 17 offline receiver and composition checks."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import ROOT, resolve, validate_board
from tools.build_selection import load_modules, load_presets, resolve as select


class GpsTests(unittest.TestCase):
    def test_service(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        self.assertIsNotNone(cc)
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "gps.exe"
            includes = ["-I" + str(ROOT / "components" / c / "include")
                        for c in ("eg_gps", "eg_gnss", "eg_peripherals")]
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            "-I" + str(ROOT / "tests/stubs"), *includes,
                            ROOT / "components/eg_gps/eg_gps.c", ROOT / "tests/gps_service_test.c",
                            "-lm", "-o", exe], check=True)
            subprocess.run([exe], check=True)

    def test_clock_priority(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        self.assertIsNotNone(cc)
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "clock.exe"
            modules = ("eg_time", "eg_events", "eg_platform", "eg_capabilities", "eg_management", "eg_system", "eg_gps", "eg_gnss", "eg_peripherals")
            includes = ["-I" + str(ROOT / "components" / c / "include") for c in modules]
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            "-I" + str(ROOT / "tests/stubs"), *includes,
                            ROOT / "components/eg_time/eg_time.c", ROOT / "tests/gps_clock_test.c",
                            "-o", exe], check=True)
            subprocess.run([exe], check=True)

    def test_profiles(self):
        modules = load_modules()
        presets = load_presets(modules)
        for chip, lcd in (("esp32s3", "lcd-rgb"), ("esp32p4", "lcd-dsi")):
            raw = json.loads((ROOT / f"tests/fixtures/gps-ui-{chip}.json").read_text())
            validate_board(raw)
            board = resolve({raw["id"]: raw}, raw["id"], raw["default_variant"])
            def choose(features, drivers):
                return set(select(modules, presets, board, "generic-configurable",
                                  features=features, drivers=drivers)["selected"])
            screen = [lcd, "touch-capacitive", "backlight-pwm"]
            self.assertNotIn("gps-tools", choose([], ["gnss-nmea"]))
            self.assertNotIn("gnss-nmea", choose(["gps-tools"], screen))
            full = choose(["gps-tools", "peripheral-tools"], screen + ["storage-flash", "gnss-nmea"])
            self.assertNotIn("gps-offline", full)
            extra = choose(["gps-offline"], screen + ["storage-flash"])
            self.assertTrue({"gps-offline", "gps-tools"} <= extra)
            self.assertNotIn("gnss-nmea", extra)
            self.assertTrue({"ui-managers", "gps-tools", "gnss-nmea", "storage-flash"} <= full)
