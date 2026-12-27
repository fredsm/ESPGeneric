"""Connection policy and ownership tests; no real networking."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select

ROOT = Path(__file__).resolve().parents[1]


class ConnectivityTests(unittest.TestCase):
    def test_manager_selection(self):
        registry = load_registry()
        modules = load_modules()
        presets = load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            for mode in ("board-specific", "generic-configurable"):
                board = resolve(registry, target=target)
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["connectivity"])["selected"], ["connectivity"])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["connectivity", "storage"])["selected"],
                                 ["connectivity", "storage"])

    def test_connection_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc, "host C compiler required")
        components = ["eg_connectivity", "eg_capabilities", "eg_events", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")]
        includes += ["-I" + str(ROOT / "components" / name / "include") for name in components]
        sources = [ROOT / "tests/connectivity_runtime_test.c"] + [
            ROOT / "components" / name / (name + ".c") for name in components[:3]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "connection_test"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
