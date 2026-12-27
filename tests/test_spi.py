"""Test native SPI adapter against synthetic board bindings and fake SDK."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_board_bindings import fixture, select
from tools.board_profiles import generate, load_registry, ProfileError
from tools import build_selection

ROOT = Path(__file__).resolve().parents[1]


def spi_fixture(target, aux_read=True):
    board = fixture(target)
    board["interfaces"] = [i for i in board["interfaces"] if i["kind"] == "spi"]
    board["interfaces"].append({"id": "aux-spi", "kind": "spi", "instance": 2,
        "pins": {"sclk": 7, "mosi": None if aux_read else 8,
                 "miso": 8 if aux_read else None}, "rate": 1000000})
    if not aux_read:
        board["input_only_pins"].remove(8)
    board["devices"] = [d for d in board["devices"] if d["kind"] == "spi"]
    board["devices"][0]["driver"] = "spi"
    board["devices"].append(dict(board["devices"][0], id="display-two", cs=12,
                                 mode=3, cs_active_high=True, clock_hz=2000000))
    for n, pin in enumerate((1, 2, 5, 9)):
        board["devices"].append(dict(board["devices"][0], id=f"aux-{n+1}", cs=pin,
                                     interface="aux-spi", clock_hz=1000000))
    return board


class SpiTests(unittest.TestCase):
    def test_selection_and_cs_validation(self):
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            board = spi_fixture(target)
            selected = select(board)
            self.assertEqual(build_selection.resolve(modules, presets, selected)["selected"], [])
            self.assertEqual(build_selection.resolve(modules, presets, selected,
                drivers=["spi"])["selected"], ["spi"])
            generic = select(load_registry()["generic-" + target])
            self.assertEqual(build_selection.resolve(modules, presets, generic,
                mode="generic-configurable", drivers=["spi"])["selected"], ["spi"])
            board["devices"][1]["cs"] = 11
            with self.assertRaises(ProfileError):
                select(board)
            board["devices"][1]["cs"] = 12
            board["devices"][0]["driver"] = "i2c"
            with self.assertRaisesRegex(ProfileError, "does not support spi bindings"):
                build_selection.resolve(modules, presets, select(board))

    @unittest.skipUnless(shutil.which("cc"), "requires host C compiler")
    def test_spi_native_contract(self):
        for target in ("esp32s3", "esp32p4"):
            for board, bound, aux_read in ((spi_fixture(target), True, True),
                    (spi_fixture(target, False), True, False),
                    (load_registry()["generic-" + target], False, True)):
                with self.subTest(target=target, verified=bound, aux_read=aux_read), tempfile.TemporaryDirectory() as tmp:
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
                        "#define ESP_ERR_TIMEOUT 4\n#define ESP_ERR_NO_MEM 5\n#define ESP_ERR_NOT_SUPPORTED 6\n")
                    exe = out / "test"
                    command = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                               "-I", str(out), "-I", str(ROOT / "tests/stubs"),
                               f"-DTEST_BOUND={int(bound)}", f"-DTEST_AUX_READ={int(aux_read)}"]
                    for c in ("eg_board", "eg_platform", "eg_resources", "eg_driver", "eg_spi"):
                        command += ["-I", str(ROOT / "components" / c / "include")]
                    for c in ("eg_board", "eg_resources", "eg_driver", "eg_spi"):
                        command += [str(ROOT / "components" / c / (c + ".c"))]
                    command += [str(ROOT / "tests/spi_test.c"), "-o", str(exe)]
                    subprocess.run(command, check=True)
                    subprocess.run([str(exe)], check=True)
