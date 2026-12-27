"""UART compile/selection and fake native SDK on synthetic, never flashed boards."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_board_bindings import fixture, select
from tools.board_profiles import generate, load_registry, ProfileError
from tools import build_selection

ROOT = Path(__file__).resolve().parents[1]


def uart_fixture(target, aux_receive=True):
    board = fixture(target)
    board["interfaces"] = [i for i in board["interfaces"] if i["kind"] == "uart"]
    board["devices"] = [d for d in board["devices"] if d["kind"] == "uart"]
    board["devices"][0]["driver"] = "uart"
    board["assignable_pins"] += [39, 40]
    board["input_only_pins"] += [40]
    board["interfaces"].append({"id": "aux-uart", "kind": "uart",
        "instance": 4 if target == "esp32p4" else 2,
        "pins": {"tx": None if aux_receive else 39, "rx": 40 if aux_receive else None},
        "rate": 9600})
    board["devices"].append(dict(board["devices"][0], id="aux-one", interface="aux-uart"))
    return board


class UartTests(unittest.TestCase):
    def test_selection_and_console_validation(self):
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            board = uart_fixture(target)
            selected = select(board)
            self.assertEqual(build_selection.resolve(modules, presets, selected)["selected"], [])
            self.assertEqual(build_selection.resolve(modules, presets, selected,
                drivers=["uart"])["selected"], ["uart"])
            generic = select(load_registry()["generic-" + target])
            self.assertEqual(build_selection.resolve(modules, presets, generic,
                mode="generic-configurable", drivers=["uart"])["selected"], ["uart"])
            board["interfaces"][0]["instance"] = 0
            with self.assertRaises(ProfileError):
                select(board)
            board["interfaces"][0]["instance"] = 1
            board["devices"].append(dict(board["devices"][0], id="gps-two"))
            with self.assertRaises(ProfileError):
                select(board)
            board["devices"].pop()
            board["devices"][0]["driver"] = "gpio"
            with self.assertRaisesRegex(ProfileError, "does not support uart bindings"):
                build_selection.resolve(modules, presets, select(board))

    @unittest.skipUnless(shutil.which("cc"), "requires host C compiler")
    def test_uart_native_contract(self):
        for target in ("esp32s3", "esp32p4"):
            cases = ((uart_fixture(target), True, True, 0),
                     (uart_fixture(target, False), True, False, 0),
                     (uart_fixture(target), True, True, 1),
                     (load_registry()["generic-" + target], False, True, 0))
            for board, bound, aux_rx, console in cases:
                with self.subTest(target=target, bound=bound, aux_rx=aux_rx, console=console), tempfile.TemporaryDirectory() as tmp:
                    out = Path(tmp)
                    generate(select(board), out)
                    (out / "sdkconfig.h").write_text(
                        "#pragma once\n#define CONFIG_IDF_TARGET_" + target.upper() +
                        " 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n"
                        "#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                        "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n"
                        f"#define CONFIG_ESP_CONSOLE_UART_NUM {console}\n")
                    (out / "esp_err.h").write_text(
                        "#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n"
                        "#define ESP_FAIL -1\n#define ESP_ERR_INVALID_STATE 1\n"
                        "#define ESP_ERR_INVALID_ARG 2\n#define ESP_ERR_NOT_FOUND 3\n"
                        "#define ESP_ERR_TIMEOUT 4\n#define ESP_ERR_NO_MEM 5\n"
                        "#define ESP_ERR_NOT_SUPPORTED 6\n")
                    exe = out / "test"
                    command = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                               "-I", str(out), "-I", str(ROOT / "tests/stubs"),
                               f"-DTEST_BOUND={int(bound)}", f"-DTEST_AUX_RX={int(aux_rx)}",
                               f"-DTEST_CONSOLE={console}"]
                    for c in ("eg_board", "eg_platform", "eg_resources", "eg_driver", "eg_uart"):
                        command += ["-I", str(ROOT / "components" / c / "include")]
                    for c in ("eg_board", "eg_resources", "eg_driver", "eg_uart"):
                        command += [str(ROOT / "components" / c / (c + ".c"))]
                    command += [str(ROOT / "tests/uart_test.c"), "-o", str(exe)]
                    subprocess.run(command, check=True)
                    subprocess.run([str(exe)], check=True)
