"""Ensure C core APIs can be linked by C++ manager/driver clients."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class CppRuntimeTests(unittest.TestCase):
    def test_c_cpp_linkage(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        cxx = shutil.which(os.environ.get("CXX", "c++"))
        if not cc or not cxx:
            if os.environ.get("CI"):
                self.fail("Host C and C++ compilers required in CI")
            self.skipTest("Host C/C++ toolchain not installed")
        root = Path(__file__).resolve().parents[1]
        components = root / "components"
        include_args = [arg for path in sorted(components.glob("*/include"))
                        for arg in ("-I", str(path))]
        include_args += ["-I", str(root / "tests/stubs")]
        names = ("eg_events", "eg_lifecycle", "eg_resources", "eg_capabilities", "eg_config", "eg_console", "eg_power", "eg_tools", "eg_management")
        with tempfile.TemporaryDirectory() as tmp:
            objects = []
            for name in names:
                obj = Path(tmp) / (name + ".o")
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                "-DCONFIG_PM_ENABLE=1", "-DCONFIG_IDF_TARGET_ESP32S3=1", "-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=240",
                                *include_args, "-c", str(components / name / (name + ".c")),
                                "-o", str(obj)], check=True)
                objects.append(str(obj))
            pm = Path(tmp) / "pm.o"
            subprocess.run([cc, "-std=c11", *include_args, "-c", str(root / "tests/power_pm_stub.c"),
                            "-o", str(pm)], check=True)
            objects.append(str(pm))
            exe = Path(tmp) / ("cpp.exe" if os.name == "nt" else "cpp")
            subprocess.run([cxx, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *include_args, str(root / "tests/core_cpp_test.cpp"),
                            *objects, "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
