"""Stage 11 foundation: optional composition, native gates and portable editor."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import ROOT, ProfileError, load_registry, read_json, resolve
from tools.build_selection import load_modules, load_presets, resolve as select
from tools.ci_matrix import choose, key, load_cases


class KeyboardTests(unittest.TestCase):
    def test_optional_composition(self):
        boards, modules = load_registry(), load_modules()
        presets = load_presets(modules)
        expected = ["display", "input", "render-basic", "tool-runtime", "ui-input", "ui-keyboard", "ui-manager", "ui-render"]
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertNotIn("ui-keyboard", select(modules, presets, board, mode, features=["ui-render", "ui-input"])["selected"])
                self.assertEqual(sorted(select(modules, presets, board, mode, features=["ui-keyboard"])["selected"]), expected)
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode, features=["ui-keyboard"], excludes=["ui-render"])
        configs = read_json(ROOT / "profiles/firmware-configurations.json")
        self.assertEqual({c["id"] for c in configs if "ui-keyboard" in c["features"]},
                         {"devkitc-s3-workload-demo", "guition-p4-workload-demo"})

    def test_native_gates(self):
        cases, modules = load_cases()
        budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
        selected, mode, _ = choose(cases, modules, "fast", paths=["features/ui-keyboard/manifest.json"])
        self.assertEqual(mode, "fast")
        for target in ("esp32s3", "esp32p4"):
            for case in ("ui-keyboard", "ui-keyboard-fixture"):
                ident = target + "/" + case
                self.assertIn(ident, set(map(key, selected)))
                entry = budgets["cases"][ident]
                self.assertIn("ui-keyboard", entry["selected"])
                self.assertLessEqual(entry["limit"]["diram"] - entry["baseline"]["diram"], 2048)
        self.assertIn("esp32p4/portrait-sd-fixture", set(map(key, selected)))
        for target in ("esp32s3", "esp32p4"):
            self.assertIn(target + "/ui-shell-fixture", set(map(key, selected)))
            self.assertIn(target + "/ui-managers-fixture", set(map(key, selected)))
            self.assertIn(target + "/gps-ui-fixture", set(map(key, selected)))
            self.assertIn(target + "/gps-offline-fixture", set(map(key, selected)))
            self.assertIn(target + "/private-ui-fixture", set(map(key, selected)))
            self.assertIn(target + "/studio-ui-fixture", set(map(key, selected)))
        self.assertEqual(len(selected), 27)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_keyboard", "eg_capabilities", "eg_events", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/keyboard_runtime_test.c", ROOT / "components/eg_keyboard/eg_keyboard.c", ROOT / "components/eg_keyboard/eg_keyboard_layout.c", ROOT / "components/eg_capabilities/eg_capabilities.c"]
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("keyboard.exe" if os.name == "nt" else "keyboard")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", *includes, *map(str, sources), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_layout(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        includes = ["-I" + str(ROOT / "tests/stubs"), "-I" + str(ROOT / "components/eg_keyboard/include")]
        sources = [ROOT / "tests/keyboard_layout_test.c", ROOT / "components/eg_keyboard/eg_keyboard_layout.c"]
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("keyboard-layout.exe" if os.name == "nt" else "keyboard-layout")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", *includes, *map(str, sources), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_modal(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_ui_input", "eg_ui", "eg_tools", "eg_display", "eg_input", "eg_gestures", "eg_touch",
                      "eg_capabilities", "eg_events", "eg_resources", "eg_platform", "eg_keyboard"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "components" / c / (c + ".c") for c in components if c not in {"eg_platform", "eg_keyboard"}]
        sources += [ROOT / "components/eg_keyboard" / name for name in ("eg_keyboard.c", "eg_keyboard_layout.c", "eg_keyboard_modal.c")]
        with tempfile.TemporaryDirectory() as tmp:
            for name in ("keyboard_modal_test.c", "ui_input_test.c"):
                exe = Path(tmp) / ("modal.exe" if os.name == "nt" else "modal")
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", "-DEG_UI_INPUT_MODAL=1",
                                *includes, str(ROOT / "tests" / name), *map(str, sources), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)

    def test_render(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_ui_input", "eg_ui", "eg_tools", "eg_display", "eg_input", "eg_gestures", "eg_touch",
                      "eg_capabilities", "eg_events", "eg_resources", "eg_platform", "eg_keyboard", "eg_ui_render", "eg_render"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "components" / c / (c + ".c") for c in components if c not in {"eg_platform", "eg_keyboard"}]
        sources += [ROOT / "components/eg_keyboard" / name for name in ("eg_keyboard.c", "eg_keyboard_layout.c", "eg_keyboard_modal.c", "eg_keyboard_render.c")]
        with tempfile.TemporaryDirectory() as tmp:
            for name in ("keyboard_render_test.c", "ui_render_test.c"):
                exe = Path(tmp) / ("keyboard-render.exe" if os.name == "nt" else "keyboard-render")
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic", "-DEG_UI_INPUT_MODAL=1",
                                "-DEG_RENDER_KEYBOARD=1", *includes, str(ROOT / "tests" / name), *map(str, sources), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)
