"""Mock native transport APIs, exercising both UART and USB console branches."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class ConsoleTransportTests(unittest.TestCase):
    def test_native_adapter_contract(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            if os.environ.get("CI"):
                self.fail("Host C compiler is required in CI")
            self.skipTest("Host C compiler not installed")
        root = Path(__file__).resolve().parents[1]
        console = root / "components/eg_console"
        with tempfile.TemporaryDirectory() as tmp:
            for transport, vfs in (("UART", False), ("USB_SERIAL_JTAG", False), ("USB_SERIAL_JTAG", True)):
                with self.subTest(transport=transport, vfs=vfs):
                    exe = Path(tmp) / (transport + (".exe" if os.name == "nt" else ""))
                    for flags in ([], ["-DEG_CONSOLE_COOPERATIVE=1", "-DconfigTICK_RATE_HZ=100"]):
                        subprocess.run([
                            cc, *flags, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            "-D" + "CONFIG_ESP_CONSOLE_" + transport + "=1",
                            *(["-DCONFIG_VFS_SUPPORT_IO=1"] if vfs else []),
                            "-I", str(root / "tests/stubs"), "-I", str(console / "include"),
                            str(console / "eg_console.c"), str(console / "eg_console_transport.c"),
                            str(root / "tests/console_transport_test.c"), "-o", str(exe),
                        ], check=True)
                        subprocess.run([str(exe)], check=True)
