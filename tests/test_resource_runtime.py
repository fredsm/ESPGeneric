"""Host test for the resource/capability core and heap snapshot adapter."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class ResourceRuntimeTests(unittest.TestCase):
    def test_c_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            if os.environ.get("CI"):
                self.fail("Host C compiler is required in CI")
            self.skipTest("Host C compiler not installed")
        root = Path(__file__).resolve().parents[1]
        components = root / "components"
        names = ("eg_resources", "eg_capabilities", "eg_memory")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("resources.exe" if os.name == "nt" else "resources")
            includes = [components / name / "include" for name in (*names, "eg_platform")]
            sources = [components / name / (name + ".c") for name in names]
            subprocess.run([
                cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                "-I", str(root / "tests/stubs"),
                *[arg for path in includes for arg in ("-I", str(path))],
                *map(str, sources), str(root / "tests/resource_runtime_test.c"),
                "-o", str(exe),
            ], check=True)
            subprocess.run([str(exe)], check=True)
