"""Headless tool catalog and independent composition gates."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT = Path(__file__).resolve().parents[1]


class ToolTests(unittest.TestCase):
    def test_selection(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["tool-runtime"])["selected"], ["tool-runtime"])
        # Execution-aware sleep admission is deliberately deferred to 6D-6F.
        self.assertFalse(power_sleep_supported(["power", "tool-runtime"]))

    def test_budget_cli_case(self):
        result = subprocess.run([sys.executable, "-m", "tools.verify_stage0", "--help"],
                                cwd=ROOT, check=True, capture_output=True, text=True)
        self.assertIn("tool-runtime", result.stdout)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_tools", "eg_capabilities", "eg_lifecycle", "eg_events", "eg_platform"]
        includes = ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/tools_runtime_test.c"] + [
            ROOT / "components" / c / (c + ".c") for c in components[:-1]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("tools.exe" if os.name == "nt" else "tools")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
