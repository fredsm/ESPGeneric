"""Optional add-ons, reference catalog, persistence and native composition."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve, read_json, validate_board, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select

ROOT = Path(__file__).resolve().parents[1]


class AddonTests(unittest.TestCase):
    def test_selection_and_budgets(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
        ref = budgets["stage6_render_reference"]
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                self.assertEqual(sorted(select(modules, presets, board, mode, features=["addon-manager"])["selected"]),
                                 ["addon-manager", "tool-runtime"])
                self.assertEqual(sorted(select(modules, presets, board, mode, features=["reference-tools"])["selected"]),
                                 ["addon-manager", "reference-tools", "tool-runtime"])
                self.assertEqual(select(modules, presets, board, mode, features=["tool-runtime"])["selected"], ["tool-runtime"])
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode, features=["reference-tools"], excludes=["addon-manager"])
            b = read_json(ROOT / "tests/fixtures" / f"ui-input-fixture-{target}.json")
            validate_board(b)
            fixture = resolve({b["id"]: b}, b["id"])
            for case, base, profile, features, drivers in (
                ("reference-tools", "tool-runtime", board, ["reference-tools"], []),
                ("reference-console", "tool-console", board, ["reference-tools", "tool-console"], []),
                ("reference-ui", "ui-render-fixture", fixture, ["reference-tools", "ui-render", "ui-input",
                    "input-buttons", "input-rotary", "input-gestures"], ["lcd-spi", "touch-capacitive"])):
                entry = budgets["cases"][target + "/" + case]
                self.assertEqual(sorted(select(modules, presets, profile, features=features, drivers=drivers)["selected"]), entry["selected"])
                self.assertEqual(entry["baseline"], ref["measurements"][target + "/" + base])
                self.assertEqual(entry["reference_run"], ref["run"])
                for metric in ("bin", "image", "diram"):
                    self.assertEqual(entry["limit"][metric] - entry["baseline"][metric], 1024 if metric == "diram" else 16384)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_addons", "eg_reference_tools", "eg_ui_render", "eg_render", "eg_ui", "eg_tools",
                      "eg_display", "eg_capabilities", "eg_events", "eg_resources", "eg_platform", "eg_config", "eg_memory"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/addon_runtime_test.c"] + [ROOT / "components" / c / (c + ".c") for c in components[:-3]]
        sources += [ROOT / "components" / p for p in ["eg_addons/eg_addon_console.c", "eg_config/eg_config.c",
                    "eg_config/eg_tool_prefs.c", "eg_config/eg_tool_prefs_store.c"]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("addon.exe" if os.name == "nt" else "addon")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
