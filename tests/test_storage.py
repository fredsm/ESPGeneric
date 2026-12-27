"""Host storage lifecycle tests; no actual filesystem or hardware."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, generate

ROOT = Path(__file__).resolve().parents[1]


class StorageTests(unittest.TestCase):
    def test_storage_selection_and_isolation(self):
        registry = load_registry()
        modules = load_modules()
        presets = load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            for mode in ("board-specific", "generic-configurable"):
                board = resolve(registry, target=target)
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                composition = select(modules, presets, board, mode, features=["storage"])
                self.assertEqual(composition["selected"], ["storage"])
                with tempfile.TemporaryDirectory() as temp:
                    out = Path(temp)
                    generate(composition, out)
                    self.assertIn("EG_BUILD_HAS_STORAGE 1",
                                  (out / "eg_features_generated.h").read_text())

    def test_storage_runtime(self):
        self._run_runtime("storage_runtime_test.c")

    def test_filesystem_runtime(self):
        self._run_runtime("filesystem_runtime_test.c")

    def _run_runtime(self, source):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            if os.environ.get("CI"):
                self.fail("Host C compiler is required in CI")
            self.skipTest("Host C compiler not installed")
        components = ROOT / "components"
        names = ("eg_storage", "eg_capabilities", "eg_lifecycle", "eg_events")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("storage.exe" if os.name == "nt" else "storage")
            includes = [components / name / "include" for name in (*names, "eg_platform")]
            sources = [components / name / (name + ".c") for name in names]
            sources.append(components / "eg_storage" / "eg_fs.c")
            subprocess.run([
                cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                "-I", str(ROOT / "tests/stubs"),
                *[arg for path in includes for arg in ("-I", str(path))],
                *map(str, sources), str(ROOT / "tests" / source),
                "-o", str(exe),
            ], check=True)
            subprocess.run([str(exe)], check=True)
