"""Native STA contract tests with mocked SDK and real connection ownership."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select

ROOT = Path(__file__).resolve().parents[1]


class WifiTests(unittest.TestCase):
    def test_native_wifi_selection(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        for mode in ("board-specific", "generic-configurable"):
            s3 = resolve(boards, target="esp32s3")
            p4 = resolve(boards, target="esp32p4")
            self.assertEqual(select(modules, presets, s3, mode, drivers=["wifi-native"])["selected"],
                             ["connectivity", "network", "wifi-native"])
            with self.assertRaises(ProfileError):
                select(modules, presets, p4, mode, drivers=["wifi-native"])
            with self.assertRaises(ProfileError):
                select(modules, presets, s3, mode, drivers=["wifi-native"], excludes=["network"])

    def test_hotspot_selection(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        for mode in ("board-specific", "generic-configurable"):
            s3 = resolve(boards, target="esp32s3")
            p4 = resolve(boards, target="esp32p4")
            self.assertEqual(select(modules, presets, s3, mode, drivers=["wifi-hotspot"])["selected"],
                             ["connectivity", "network", "wifi-hotspot", "wifi-native"])
            with self.assertRaises(ProfileError):
                select(modules, presets, p4, mode, drivers=["wifi-hotspot"])
            with self.assertRaises(ProfileError):
                select(modules, presets, s3, mode, drivers=["wifi-hotspot"], excludes=["wifi-native"])

    def test_wifi_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_wifi_native", "eg_connectivity", "eg_capabilities", "eg_events", "eg_network", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests" / p) for p in ("wifi_stubs", "network_stubs", "stubs")]
        includes += ["-I" + str(ROOT / "components" / p / "include") for p in components]
        sources = [ROOT / "tests/wifi_runtime_test.c"] + [
            ROOT / "components" / p / (p + ".c") for p in components[:4]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "wifi_test"
            for hotspot in (0, 1):
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                                f"-DCONFIG_ESP_WIFI_SOFTAP_SUPPORT={hotspot}",
                                *includes, *map(str, sources), "-o", str(binary)], check=True)
                subprocess.run([str(binary)], check=True)
