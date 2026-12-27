"""Compile and execute the same portable C core used in firmware."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class CoreRuntimeTests(unittest.TestCase):
    def test_c_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            if os.environ.get("CI"):
                self.fail("Host C compiler is required in CI")
            self.skipTest("Host C compiler not installed")
        root = Path(__file__).resolve().parents[1]
        events = root / "components/eg_events"
        lifecycle = root / "components/eg_lifecycle"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("runtime.exe" if os.name == "nt" else "runtime")
            subprocess.run([
                cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                "-I", str(events / "include"), "-I", str(lifecycle / "include"),
                str(events / "eg_events.c"), str(lifecycle / "eg_lifecycle.c"),
                str(root / "tests/core_runtime_test.c"), "-o", str(exe),
            ], check=True)
            subprocess.run([str(exe)], check=True)
