"""Optional power policy selection and owner-task contract and native PM."""
from pathlib import Path
import os
import json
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
                        ["power", "connectivity", "network", "wifi-hosted", "ble-native"],
                        ["power", "ota", "ota-activation"],
                        ["power", "ota", "ota-activation", "ota-stream", "ota-local", "storage"]):
            self.assertTrue(power_sleep_supported(modules))
        for modules in ([], ["storage"], ["power", "serial-console"], ["power", "future"], ["power", "ota"], ["power", "ota", "ota-https", "network", "connectivity"]):
            self.assertFalse(power_sleep_supported(modules))

    def test_power_size_gates(self):
        budgets = json.loads((ROOT / "profiles/stage-0-budgets.json").read_text())
        cases = budgets["cases"]
        reference = budgets["stage4_power_reference"]["measurements"]
        # Stage 4 reference excludes later independently gated compositions.
        power_cases = {k for k, v in cases.items() if "power" in v["selected"]
                       and not {"display", "touch", "input", "tool-runtime"} & set(v["selected"])}
        self.assertEqual(power_cases - set(reference), {"esp32s3/power-psram", "esp32p4/power-psram",
                    "esp32s3/ota-activation-power", "esp32p4/ota-activation-power",
                    "esp32s3/ota-complete", "esp32p4/ota-complete"})
        self.assertEqual(len(reference), 14)
        for key, actual in reference.items():
            self.assertEqual(set(actual), {"bin", "image", "diram"})
            for metric, value in actual.items():
                self.assertLessEqual(value, cases[key]["limit"][metric])
        for target, variant in (("esp32s3", "f8r8-octal"), ("esp32p4", "f16r16-hex")):
            entry = cases[target + "/power-psram"]
            self.assertEqual((entry["variant"], entry["mode"], entry["selected"]),
                             (variant, "generic-configurable", ["power"]))
            self.assertEqual(entry["reference_run"], budgets["stage4_power_reference"]["run"])
            for metric in ("bin", "image", "diram"):
                self.assertEqual(entry["limit"][metric] - entry["baseline"][metric],
                                 8192 if metric == "diram" else 24576)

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
                for enabled, psram, presentation in ((1, 0, False), (0, 0, False),
                                                      (1, 1, False), (1, 0, True)):
                    with self.subTest(target=target, explicit_sleep=enabled, psram=psram, presentation=presentation):
                        subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                        "-DCONFIG_PM_ENABLE=1", f"-DCONFIG_IDF_TARGET_{target}=1",
                                        f"-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ={maximum}",
                                        f"-DEG_POWER_EXPLICIT_SLEEP={enabled}", f"-DCONFIG_SPIRAM={psram}",
                                        *(["-DEG_POWER_PRESENTATION_COORDINATED=1", "-DEG_POWER_TOOLS_COORDINATED=1", "-DEG_POWER_PERIPHERALS_COORDINATED=1"] if presentation else []),
                                        *includes, *map(str, sources), "-o", str(binary)], check=True)
                        subprocess.run([str(binary)], check=True)
