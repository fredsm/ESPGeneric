"""Independent presentation managers, fixed-size events and native composition gates."""
import itertools
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve, read_json
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT = Path(__file__).resolve().parents[1]


class PresentationTests(unittest.TestCase):
    def test_selection_and_size_gates(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                for bits in itertools.product((False, True), repeat=3):
                    features = [n for n, enabled in zip(("display", "touch", "input"), bits) if enabled]
                    self.assertEqual(set(select(modules, presets, board, mode,
                                                 features=features)["selected"]), set(features))
                    self.assertEqual(power_sleep_supported(["power", *features]), not features)
            for case, features in (("display", ["display"]), ("touch", ["touch"]),
                                   ("input", ["input"]), ("presentation", ["display", "input", "touch"]),
                                   ("presentation-power", ["display", "input", "power", "touch"])):
                entry = budgets["cases"][target + "/" + case]
                self.assertEqual(entry["selected"], features)
                self.assertEqual(entry["reference_run"], 52222276240)
                self.assertEqual(entry["limit"]["diram"] - entry["baseline"]["diram"], 1024)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_display", "eg_touch", "eg_input", "eg_capabilities", "eg_events", "eg_lifecycle", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs")] + [
            "-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/presentation_runtime_test.c"] + [
            ROOT / "components" / c / (c + ".c") for c in components[:-1]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("presentation.exe" if os.name == "nt" else "presentation")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
