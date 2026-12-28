"""Optional UI input routing, native composition and bounded dispatch."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve, read_json, validate_board, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select

ROOT = Path(__file__).resolve().parents[1]


class UiInputTests(unittest.TestCase):
    def test_selection_and_budgets(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                for feature in ("input", "tool-runtime", "ui-manager"):
                    self.assertNotIn("ui-input", select(modules, presets, board, mode, features=[feature])["selected"])
                self.assertEqual(sorted(select(modules, presets, board, mode, features=["ui-input"])["selected"]),
                                 budgets["cases"][target + "/ui-input"]["selected"])
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode, features=["ui-input"], excludes=["input"])
            b = read_json(ROOT / "tests/fixtures" / f"ui-input-fixture-{target}.json")
            validate_board(b)
            fixture = resolve({b["id"]: b}, b["id"])
            entry = budgets["cases"][target + "/ui-input-fixture"]
            selected = select(modules, presets, fixture, drivers=["lcd-spi", "touch-capacitive"],
                              features=["ui-input", "input-buttons", "input-rotary", "input-gestures"])["selected"]
            self.assertEqual(sorted(selected), entry["selected"])
            for case, ref_name, base in (("ui-input", "stage6_ui_reference", "ui-manager"),
                                         ("ui-input-fixture", "stage5_presentation_reference", "input-combined-fixture")):
                entry = budgets["cases"][target + "/" + case]
                ref = budgets[ref_name]
                self.assertEqual(entry["baseline"], ref["measurements"][target + "/" + base])
                self.assertEqual(entry["reference_run"], ref["run"])
                flash, ram = (8192, 1024) if case == "ui-input" else ((49152, 4096) if target == "esp32s3" else (61440, 6144))
                for metric in ("bin", "image", "diram"):
                    self.assertEqual(entry["limit"][metric] - entry["baseline"][metric], ram if metric == "diram" else flash)
        help_text = subprocess.check_output([sys.executable, "-m", "tools.verify_stage0", "--help"], cwd=ROOT, text=True)
        self.assertIn("ui-input-fixture", help_text)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_ui_input", "eg_ui", "eg_tools", "eg_display", "eg_input", "eg_gestures", "eg_touch",
                      "eg_capabilities", "eg_events", "eg_resources", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/ui_input_test.c"] + [ROOT / "components" / c / (c + ".c") for c in components[:-1]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("ui_input.exe" if os.name == "nt" else "ui_input")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
