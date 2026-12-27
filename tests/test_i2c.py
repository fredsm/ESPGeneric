"""Host-only I2C board fixtures and fake native SDK operations."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_board_bindings import fixture, select
from tools.board_profiles import generate, load_registry, ProfileError
from tools import build_selection

ROOT = Path(__file__).resolve().parents[1]


def i2c_fixture(target):
    board = fixture(target)
    board["interfaces"] = [i for i in board["interfaces"] if i["kind"] == "i2c"]
    board["interfaces"].append({"id": "aux-bus", "kind": "i2c", "instance": 1,
                                "pins": {"sda": 3, "scl": 4}, "rate": 400000})
    board["devices"] = [d for d in board["devices"] if d["kind"] == "i2c"]
    board["devices"][0]["driver"] = "i2c"
    board["devices"].append(dict(board["devices"][0], id="sensor-two", address=67))
    board["devices"].append(dict(board["devices"][0], id="aux-sensor", interface="aux-bus"))
    return board


class I2cTests(unittest.TestCase):
    def test_selection_and_address_validation(self):
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            board = i2c_fixture(target)
            selected = select(board)
            self.assertEqual(build_selection.resolve(modules, presets, selected)["selected"], [])
            self.assertEqual(build_selection.resolve(modules, presets, selected,
                drivers=["i2c"])["selected"], ["i2c"])
            generic = select(load_registry()["generic-" + target])
            self.assertEqual(build_selection.resolve(modules, presets, generic,
                mode="generic-configurable", drivers=["i2c"])["selected"], ["i2c"])
            board["devices"][1]["address"] = 66
            with self.assertRaises(ProfileError):
                select(board)  # same address allowed on different buses only
            board["devices"][1]["address"] = 67
            board["devices"][0]["driver"] = "gpio"
            with self.assertRaisesRegex(ProfileError, "does not support i2c bindings"):
                build_selection.resolve(modules, presets, select(board))

    @unittest.skipUnless(shutil.which("cc"), "requires host C compiler")
    def test_i2c_native_contract(self):
        for target in ("esp32s3", "esp32p4"):
            verified = i2c_fixture(target)
            for board, bound in ((verified, True), (load_registry()["generic-" + target], False)):
                with self.subTest(target=target, verified=bound), tempfile.TemporaryDirectory() as tmp:
                    out = Path(tmp)
                    generate(select(board), out)
                    (out / "sdkconfig.h").write_text(
                        "#pragma once\n#define CONFIG_IDF_TARGET_" + target.upper() +
                        " 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n"
                        "#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                        "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                    (out / "esp_err.h").write_text(
                        "#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n"
                        "#define ESP_FAIL -1\n#define ESP_ERR_INVALID_STATE 1\n"
                        "#define ESP_ERR_INVALID_ARG 2\n#define ESP_ERR_NOT_FOUND 3\n"
                        "#define ESP_ERR_TIMEOUT 4\n#define ESP_ERR_NO_MEM 5\n")
                    exe = out / "test"
                    command = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                               "-I", str(out), "-I", str(ROOT / "tests/stubs"), f"-DTEST_BOUND={int(bound)}"]
                    for c in ("eg_board", "eg_platform", "eg_resources", "eg_driver", "eg_i2c"):
                        command += ["-I", str(ROOT / "components" / c / "include")]
                    for c in ("eg_board", "eg_resources", "eg_driver", "eg_i2c"):
                        command += [str(ROOT / "components" / c / (c + ".c"))]
                    command += [str(ROOT / "tests/i2c_test.c"), "-o", str(exe)]
                    subprocess.run(command, check=True)
                    subprocess.run([str(exe)], check=True)
