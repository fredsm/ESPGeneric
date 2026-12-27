"""Exercise real GPIO adapter with fake ESP-IDF electrical operations."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_board_bindings import fixture, select
from tools.board_profiles import generate, load_registry, ProfileError
from tools import build_selection

ROOT = Path(__file__).resolve().parents[1]


def gpio_fixture(target):
    board = fixture(target)
    # Host-only fixture, no real board registered. Preserve only GPIO bindings.
    board["interfaces"] = []
    board["devices"] = [d for d in board["devices"] if d["kind"] == "gpio"]
    for device in board["devices"]:
        device["driver"] = "gpio"
    board["devices"][0].update(active_low=True, initial=1)
    board["devices"].append(dict(board["devices"][0], id="active-high", pin=12,
                                 active_low=False, initial=0))
    return board


class GpioTests(unittest.TestCase):
    def test_optional_typed_driver_selection(self):
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            board = select(gpio_fixture(target))
            self.assertEqual(build_selection.resolve(modules, presets, board)["selected"], [])
            self.assertEqual(build_selection.resolve(modules, presets, board, drivers=["gpio"])["selected"], ["gpio"])
            board["required_drivers"] = ["gpio"]
            self.assertEqual(build_selection.resolve(modules, presets, board)["selected"], ["gpio"])
            with self.assertRaises(ProfileError):
                build_selection.resolve(modules, presets, board, excludes=["gpio"])
            # Software drivers may not masquerade as physical board drivers.
            board["devices"][0]["driver"] = "diagnostic-loopback"
            with self.assertRaisesRegex(ProfileError, "does not support gpio bindings"):
                build_selection.resolve(modules, presets, board)
            wrong = fixture(target)
            for device in wrong["devices"]:
                device["driver"] = "gpio"
            with self.assertRaisesRegex(ProfileError, "does not support .* bindings"):
                build_selection.resolve(modules, presets, select(wrong))
            generic = select(load_registry()["generic-" + target])
            self.assertEqual(build_selection.resolve(modules, presets, generic,
                mode="generic-configurable", drivers=["gpio"])["selected"], ["gpio"])

    @unittest.skipUnless(shutil.which("cc"), "requires host C compiler")
    def test_gpio_native_contract(self):
        for target in ("esp32s3", "esp32p4"):
            verified = gpio_fixture(target)
            verified["devices"].append(dict(verified["devices"][0],
                id="foreign-pin", pin=5, driver="fixture-driver"))
            for board, bound in ((verified, True), (load_registry()["generic-" + target], False)):
                with self.subTest(target=target, verified=bound):
                    with tempfile.TemporaryDirectory() as tmp:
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
                            "#define ESP_ERR_INVALID_ARG 2\n#define ESP_ERR_NOT_FOUND 3\n")
                        exe = out / "test"
                        command = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            "-I", str(out), "-I", str(ROOT / "tests/stubs"), f"-DTEST_BOUND={int(bound)}"]
                        for c in ("eg_board", "eg_platform", "eg_resources", "eg_driver", "eg_gpio"):
                            command += ["-I", str(ROOT / "components" / c / "include")]
                        for c in ("eg_board", "eg_resources", "eg_driver", "eg_gpio"):
                            command += [str(ROOT / "components" / c / (c + ".c"))]
                        command += [str(ROOT / "tests/gpio_test.c"), "-o", str(exe)]
                        subprocess.run(command, check=True)
                        subprocess.run([str(exe)], check=True)
