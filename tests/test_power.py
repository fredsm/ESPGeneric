"""Optional power policy selection and owner-task contract; no native PM."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select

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

    def test_power_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc, "host C compiler required")
        components = ["eg_power","eg_capabilities","eg_events","eg_lifecycle","eg_system","eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")]
        includes += ["-I" + str(ROOT / "components" / name / "include") for name in components]
        sources = [ROOT / "tests/power_runtime_test.c"] + [
            ROOT / "components" / name / (name + ".c") for name in components[:4]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("power_test.exe" if os.name == "nt" else "power_test")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
