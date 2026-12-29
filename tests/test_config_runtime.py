"""Host tests of the firmware settings codec, NVS adapter and serial parser."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class ConfigRuntimeTests(unittest.TestCase):
    def test_c_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            if os.environ.get("CI"):
                self.fail("Host C compiler is required in CI")
            self.skipTest("Host C compiler not installed")
        root = Path(__file__).resolve().parents[1]
        config = root / "components/eg_config"
        console = root / "components/eg_console"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("config.exe" if os.name == "nt" else "config")
            for storage, management in ((False, False), (True, False), (True, True)):
                components = ["eg_management", "eg_management_config", "eg_management_local", "eg_capabilities", "eg_events"] if management else []
                subprocess.run([
                    cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                    *(["-DEG_CONSOLE_STORAGE=1", "-DEG_CONSOLE_CONNECTIVITY=1", "-DEG_CONSOLE_POWER_ENABLED=1"] if storage else []),
                    *(["-DEG_CONSOLE_MANAGEMENT=1", "-I"+str(root/"components/eg_platform/include")] if management else []),
                    *["-I"+str(root/"components"/c/"include") for c in components],
                    *[str(root/"components"/c/(c+".c")) for c in components],
                    "-I", str(root / "tests/stubs"),
                    "-I", str(config / "include"), "-I", str(console / "include"),
                    str(config / "eg_config.c"), str(config / "eg_config_store.c"),
                    str(console / "eg_console.c"), str(root / "tests/config_runtime_test.c"),
                    "-o", str(exe),
                ], check=True)
                subprocess.run([str(exe)], check=True)
