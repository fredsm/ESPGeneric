"""Compile the actual board, resource and driver code for synthetic target fixtures."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_board_bindings import fixture, select
from tools.board_profiles import generate, load_registry

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("cc"), "requires host C compiler")
class DriverLifecycleTests(unittest.TestCase):
    def test_native_contract(self):
        for target in ("esp32s3", "esp32p4"):
            board = fixture(target)
            board["devices"].append(dict(board["devices"][2], id="sensor-two", address=67))
            board["devices"].append(dict(board["devices"][3], id="display-two", cs=12))
            for profile, verified in ((board, True), (load_registry()["generic-" + target], False)):
                with self.subTest(target=target, verified=verified):
                    with tempfile.TemporaryDirectory() as tmp:
                        out = Path(tmp)
                        generate(select(profile), out)
                        (out / "sdkconfig.h").write_text(
                            "#pragma once\n#define CONFIG_IDF_TARGET_" + target.upper() +
                            " 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n"
                            "#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                            "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                        (out / "esp_err.h").write_text(
                            "#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n"
                            "#define ESP_FAIL -1\n#define ESP_ERR_INVALID_STATE 1\n"
                            "#define ESP_ERR_INVALID_ARG 2\n#define ESP_ERR_NOT_FOUND 3\n")
                        exe = out / "test"
                        command = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                   "-I", str(out), f"-DTEST_VERIFIED={int(verified)}"]
                        for component in ("eg_board", "eg_platform", "eg_resources", "eg_driver", "eg_lifecycle", "eg_events"):
                            command += ["-I", str(ROOT / "components" / component / "include")]
                        for component in ("eg_board", "eg_resources", "eg_driver", "eg_lifecycle", "eg_events"):
                            command.append(str(ROOT / "components" / component / (component + ".c")))
                        command += [str(ROOT / "tests/driver_lifecycle_test.c"), "-o", str(exe)]
                        subprocess.run(command, check=True)
                        subprocess.run([str(exe)], check=True)
