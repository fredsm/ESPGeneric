"""UI manager remains optional, independent of provider and screen size."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve, read_json, validate_board, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT = Path(__file__).resolve().parents[1]


class UiTests(unittest.TestCase):
    def test_selection_and_budgets(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
        ref = budgets["stage5_presentation_reference"]
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode, features=["tool-runtime"])["selected"], ["tool-runtime"])
                self.assertEqual(select(modules, presets, board, mode, features=["ui-manager"])["selected"],
                                 ["display", "tool-runtime", "ui-manager"])
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode, features=["ui-manager"], excludes=["display"])
            b = read_json(ROOT / "tests/fixtures" / f"lcd-{target}.json")
            validate_board(b)
            fixture = resolve({b["id"]: b}, b["id"])
            for case, base, profile, drivers in (("ui-manager", "display", board, []),
                                               ("ui-manager-fixture", "lcd-qspi-fixture", fixture, ["lcd-spi"])):
                entry = budgets["cases"][target + "/" + case]
                self.assertEqual(sorted(select(modules, presets, profile, drivers=drivers, features=["ui-manager"])["selected"]), entry["selected"])
                self.assertEqual(entry["baseline"], ref["measurements"][target + "/" + base])
                self.assertEqual(entry["reference_run"], ref["run"])
                for metric in ("image", "bin", "diram"):
                    self.assertEqual(entry["limit"][metric] - entry["baseline"][metric], 1024 if metric == "diram" else 12288)
        self.assertFalse(power_sleep_supported(["power", "display", "tool-runtime", "ui-manager"]))
        self.assertTrue(power_sleep_supported(["power", "presentation-power", "display", "touch", "tool-runtime", "ui-manager"]))
        help_text = subprocess.check_output([sys.executable, "-m", "tools.verify_stage0", "--help"], cwd=ROOT, text=True)
        self.assertIn("ui-manager-fixture", help_text)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_ui", "eg_tools", "eg_display", "eg_capabilities", "eg_events", "eg_lifecycle", "eg_resources", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/ui_runtime_test.c"] + [ROOT / "components" / c / (c + ".c") for c in components[:-1]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("ui.exe" if os.name == "nt" else "ui")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
