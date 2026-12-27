"""Registered schematic-reviewed profiles; host validation is not hardware testing."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import load_registry, resolve, generate, TARGETS
from tools import build_selection

ROOT = Path(__file__).resolve().parents[1]
BOARDS = {"esp32s3": "esp32-s3-devkitc-1-v1-1-n16r8",
          "esp32p4": "esp32-p4-function-ev-board-v1-5-2"}
DRIVERS = ["gpio", "i2c", "spi", "uart"]


class ReferenceBoardTests(unittest.TestCase):
    def test_routing_and_selection(self):
        registry = load_registry()
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target, board_id in BOARDS.items():
            board = resolve(registry, board_id)
            self.assertTrue(board["routing_verified"])
            self.assertEqual(board["memory"]["id"], "f16r0")
            self.assertEqual(set(board["reserved_pins"]) | set(board["assignable_pins"]),
                             TARGETS[target]["pins"])
            self.assertEqual(board["required_drivers"], [])
            self.assertEqual(board["init"], "none")
            self.assertEqual(len(board["interfaces"]), 3)
            self.assertEqual(build_selection.resolve(modules, presets, board)["selected"], [])
            self.assertEqual(set(build_selection.resolve(modules, presets, board,
                drivers=DRIVERS, features=["diagnostics"])["selected"]),
                set(DRIVERS + ["diagnostics"]))
            for mode in ("board-specific", "generic-configurable"):
                self.assertEqual(build_selection.resolve(modules, presets, board,
                    mode=mode, drivers=["uart"])["selected"], ["uart"])
            if target == "esp32s3":
                self.assertEqual(board["assignable_pins"], [4,8,9,10,11,12,13,17,18])
                self.assertFalse(any(d["kind"] == "i2c" for d in board["devices"]))
                self.assertEqual(resolve(registry, board_id, "f16r8-octal")["memory"]["psram_mb"], 8)
            else:
                self.assertEqual(board["assignable_pins"], [6,7,8,20,21,22,23,28,29,30,31,32,33,34,35,49,50,51,52])
                self.assertFalse(board["native_radio"])
                codec = next(d for d in board["devices"] if d["kind"] == "i2c")
                self.assertEqual((codec["id"], codec["address"], codec["interface"]),
                                 ("audio-codec-control", 0x18, "board-i2c"))

    @unittest.skipUnless(shutil.which("cc"), "requires host C compiler")
    def test_compiled_declared_and_ready_are_independent(self):
        registry = load_registry()
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target, board_id in BOARDS.items():
            for bound, selected in ((True, False), (True, True), (False, True), (False, False)):
                with self.subTest(target=target, bound=bound, selected=selected), tempfile.TemporaryDirectory() as tmp:
                    out = Path(tmp)
                    board = resolve(registry, board_id if bound else "generic-" + target)
                    composition = build_selection.resolve(modules, presets, board,
                        drivers=DRIVERS if selected else [], features=["diagnostics"] if selected else [])
                    generate(board, out)
                    self.assertEqual("CONFIG_ESP_CONSOLE_UART_DEFAULT=y" in
                                     (out / "sdkconfig.board").read_text(), bound)
                    build_selection.generate(composition, out / "composition")
                    flash = board["memory"]["flash_mb"]
                    (out / "sdkconfig.h").write_text(
                        "#pragma once\n#define CONFIG_IDF_TARGET_" + target.upper() +
                        f" 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_{flash}MB 1\n"
                        "#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                        "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                    (out / "esp_err.h").write_text(
                        "#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n"
                        "#define ESP_ERR_INVALID_STATE 1\n#define ESP_ERR_INVALID_ARG 2\n"
                        "#define ESP_ERR_NOT_FOUND 3\n")
                    exe = out / "test"
                    command = ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                               "-I", str(out), "-I", str(out / "composition"), "-I", str(ROOT / "main"),
                               f"-DTEST_BOUND={int(bound)}", f"-DTEST_SELECTED={int(selected)}"]
                    for c in ("eg_board", "eg_platform", "eg_capabilities", "eg_resources", "eg_driver"):
                        command += ["-I", str(ROOT / "components" / c / "include")]
                    for c in ("eg_board", "eg_capabilities", "eg_resources", "eg_driver"):
                        command += [str(ROOT / "components" / c / (c + ".c"))]
                    command += [str(ROOT / "tests/reference_boards_test.c"), "-o", str(exe)]
                    subprocess.run(command, check=True)
                    subprocess.run([str(exe)], check=True)
