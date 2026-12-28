"""Optional power policy selection and owner-task contract and native PM."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT = Path(__file__).resolve().parents[1]

class PowerTests(unittest.TestCase):
    def test_power_selection(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            for mode in ("board-specific", "generic-configurable"):
                board = resolve(boards, target=target)
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode, features=["power"])["selected"], ["power"])
                self.assertEqual(set(select(modules, presets, board, mode,
                    features=["power", "network", "storage"])["selected"]),
                    {"power", "connectivity", "network", "storage"})
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode, features=["power"], excludes=["power"])

    def test_sleep_composition(self):
        for modules in (["power"], ["power", "network", "connectivity", "wifi-native"],
                        ["power", "storage", "storage-flash", "spi"],
                        ["power", "connectivity", "network", "wifi-hosted", "ble-native"]):
            self.assertTrue(power_sleep_supported(modules))
        for modules in ([], ["storage"], ["power", "serial-console"], ["power", "future"]):
            self.assertFalse(power_sleep_supported(modules))

    def test_power_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc, "host C compiler required")
        components = ["eg_power","eg_capabilities","eg_events","eg_lifecycle","eg_system","eg_platform","eg_resources","eg_board"]
        includes = ["-I" + str(ROOT / "tests/stubs")]
        includes += ["-I" + str(ROOT / "components" / name / "include") for name in components]
        sources = [ROOT / "tests/power_runtime_test.c", ROOT / "tests/power_pm_stub.c"] + [
            ROOT / "components" / name / (name + ".c") for name in components[:4]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("power_test.exe" if os.name == "nt" else "power_test")
            for target, maximum in (("ESP32S3", 240), ("ESP32P4", 360), ("ESP32P4", 400)):
                with self.subTest(target=target, maximum=maximum):
                    subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                    "-DCONFIG_PM_ENABLE=1", f"-DCONFIG_IDF_TARGET_{target}=1", f"-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ={maximum}",
                                    *includes, *map(str, sources), "-o", str(binary)], check=True)
                    subprocess.run([str(binary)], check=True)

    def test_explicit_sleep_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc, "host C compiler required")
        components = ["eg_power", "eg_capabilities", "eg_events", "eg_resources", "eg_board", "eg_system", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")]
        includes += ["-I" + str(ROOT / "components" / name / "include") for name in components]
        sources = [ROOT / "tests/power_sleep_test.c", ROOT / "tests/power_pm_stub.c",
                   ROOT / "components/eg_power/eg_power_sleep.c"] + [
            ROOT / "components" / name / (name + ".c") for name in components[:4]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("sleep_test.exe" if os.name == "nt" else "sleep_test")
            for target, maximum in (("ESP32S3", 240), ("ESP32P4", 360)):
                for enabled, psram in ((1, 0), (0, 0), (1, 1)):
                    with self.subTest(target=target, explicit_sleep=enabled, psram=psram):
                        subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                        "-DCONFIG_PM_ENABLE=1", f"-DCONFIG_IDF_TARGET_{target}=1",
                                        f"-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ={maximum}",
                                        f"-DEG_POWER_EXPLICIT_SLEEP={enabled}", f"-DCONFIG_SPIRAM={psram}",
                                        *includes, *map(str, sources), "-o", str(binary)], check=True)
                        subprocess.run([str(binary)], check=True)
