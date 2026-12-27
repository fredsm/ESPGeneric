"""Host-only protocol/adapter tests. The fake SDK does not establish hardware operation."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select

ROOT = Path(__file__).resolve().parents[1]


class NetworkTests(unittest.TestCase):
    def test_network_selection(self):
        modules = load_modules()
        presets = load_presets(modules)
        boards = load_registry()
        for target in ("esp32s3", "esp32p4"):
            for mode in ("board-specific", "generic-configurable"):
                board = resolve(boards, target=target)
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["network"])["selected"], ["connectivity", "network"])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["connectivity"])["selected"], ["connectivity"])
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode, features=["network"], excludes=["connectivity"])

    def test_network_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_network", "eg_connectivity", "eg_capabilities", "eg_events", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/network_stubs"), "-I" + str(ROOT / "tests/stubs")]
        includes += ["-I" + str(ROOT / "components" / name / "include") for name in components]
        sources = [ROOT / "tests/network_runtime_test.c"] + [
            ROOT / "components" / name / (name + ".c") for name in components[:4]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "network_test"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
