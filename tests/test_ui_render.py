"""Optional UI renderer, native composition and bounded redraw."""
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


class UiRenderTests(unittest.TestCase):
    def test_selection_and_budgets(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                for feature in ("render-basic", "tool-runtime", "ui-manager", "ui-input"):
                    self.assertNotIn("ui-render", select(modules, presets, board, mode, features=[feature])["selected"])
                self.assertEqual(sorted(select(modules, presets, board, mode, features=["ui-render"])["selected"]),
                                 budgets["cases"][target + "/ui-render"]["selected"])
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode, features=["ui-render"], excludes=["render-basic"])
            b = read_json(ROOT / "tests/fixtures" / f"ui-input-fixture-{target}.json")
            validate_board(b)
            fixture = resolve({b["id"]: b}, b["id"])
            entry = budgets["cases"][target + "/ui-render-fixture"]
            selected = select(modules, presets, fixture, drivers=["lcd-spi", "touch-capacitive"],
                              features=["ui-render", "ui-input", "input-buttons", "input-rotary", "input-gestures"])["selected"]
            self.assertEqual(sorted(selected), entry["selected"])
            b = read_json(ROOT / "tests/fixtures" / f"presentation-full-fixture-{target}.json")
            validate_board(b)
            entry = budgets["cases"][target + "/ui-render-scanout"]
            fixture = resolve({b["id"]: b}, b["id"], variant_id=entry["variant"])
            driver = "lcd-rgb" if target == "esp32s3" else "lcd-dsi"
            selected = select(modules, presets, fixture, drivers=["backlight-pwm", driver, "touch-capacitive"],
                              features=["ui-render", "ui-input", "input-gestures"])["selected"]
            self.assertEqual(sorted(selected), entry["selected"])
            for case, ref_name, base in (("ui-render", "stage6_ui_reference", "ui-manager"),
                                         ("ui-render-fixture", "stage6_input_reference", "ui-input-fixture"),
                                         ("ui-render-scanout", "stage6_input_reference", "presentation-full-fixture")):
                entry = budgets["cases"][target + "/" + case]
                ref = budgets[ref_name]
                self.assertEqual(entry["baseline"], ref["measurements"][target + "/" + base])
                self.assertEqual(entry["reference_run"], ref["run"])
                flash, ram = (24576, 2048) if case == "ui-render-scanout" else (16384, 1024)
                for metric in ("bin", "image", "diram"):
                    self.assertEqual(entry["limit"][metric] - entry["baseline"][metric], ram if metric == "diram" else flash)
        help_text = subprocess.check_output([sys.executable, "-m", "tools.verify_stage0", "--help"], cwd=ROOT, text=True)
        self.assertIn("ui-render-fixture", help_text)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_ui_render", "eg_render", "eg_ui", "eg_tools", "eg_display",
                      "eg_capabilities", "eg_events", "eg_resources", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/ui_render_test.c"] + [ROOT / "components" / c / (c + ".c") for c in components[:-1]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("ui_render.exe" if os.name == "nt" else "ui_render")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

