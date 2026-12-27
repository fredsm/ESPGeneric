"""Native BLE composition and mocked owner lifecycle."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select

ROOT = Path(__file__).resolve().parents[1]

class BleTests(unittest.TestCase):
    def test_selection(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        for mode in ("board-specific", "generic-configurable"):
            s3 = resolve(boards, target="esp32s3")
            p4 = resolve(boards, target="esp32p4")
            self.assertEqual(set(select(modules, presets, s3, mode, drivers=["ble-native"])["selected"]),
                             {"connectivity", "ble-native"})
            with self.assertRaises(ProfileError):
                select(modules, presets, p4, mode, drivers=["ble-native"])
            self.assertEqual(set(select(modules, presets, s3, mode, drivers=["wifi-hotspot","ble-native","ethernet-spi"])["selected"]),
                             {"connectivity","network","wifi-native","wifi-hotspot","ble-native","ethernet-spi"})

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_ble_native","eg_connectivity","eg_capabilities","eg_events","eg_platform"]
        includes = ["-I" + str(ROOT / "tests" / p) for p in ("ble_stubs","wifi_stubs","network_stubs","stubs")]
        includes += ["-I" + str(ROOT / "components" / p / "include") for p in components]
        sources = [ROOT / "tests/ble_runtime_test.c"] + [ROOT / "components" / p / (p + ".c") for p in components[:4]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("ble_test.exe" if os.name == "nt" else "ble_test")
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-DESP_ERR_TIMEOUT=0x107",
                            *includes,*map(str,sources),"-o",str(binary)],check=True)
            subprocess.run([str(binary)],check=True)
