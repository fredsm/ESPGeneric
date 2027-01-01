"""Host test for the resource/capability core and heap snapshot adapter."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class ResourceRuntimeTests(unittest.TestCase):
    def test_c_runtime(self):
        self.compile_and_run("resource_runtime_test.c", ("eg_resources", "eg_capabilities", "eg_memory"))

    def test_resource_budget(self):
        self.compile_and_run("resource_budget_test.c", ("eg_resources",),
                             ("eg_resource_contract.c", "eg_resource_budget.c"))

    def test_resource_contract(self):
        self.compile_and_run("resource_contract_test.c", ("eg_resources",), ("eg_resource_contract.c",))

    def test_generated_budgets(self):
        from tools.build import load_configurations, resolve_request
        from tools.board_profiles import generate as generate_board, load_registry
        from tools.build_selection import generate, load_modules, load_presets
        boards = load_registry()
        modules = load_modules()
        presets = load_presets(modules)
        catalog = load_configurations(boards, modules, presets)
        for name in ("devkitc-s3-budget-demo", "guition-p4-budget-demo"):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as tmp:
                board, selection = resolve_request(boards, modules, presets, catalog[name])
                generate(selection, Path(tmp))
                self.compile_and_run("resource_generated_test.c", ("eg_resources",),
                                     ("eg_resource_contract.c", "eg_resource_budget.c",
                                      Path(tmp) / "eg_budget_generated.c"))

                # Exercise the SDK adapter with the actual board and composition headers.
                board_dir = Path(tmp) / 'board'
                generate_board(board, board_dir)
                defaults = ["CONFIG_IDF_TARGET_" + board["target"].upper(),
                            "CONFIG_ESPTOOLPY_FLASHSIZE_16MB", "CONFIG_ESPTOOLPY_FLASHMODE_DIO",
                            "CONFIG_SPIRAM", "CONFIG_SPIRAM_BOOT_INIT"]
                if board["target"] == "esp32s3":
                    defaults += ["CONFIG_SPIRAM_MODE_OCT", "CONFIG_SPIRAM_SPEED_40M",
                                 "CONFIG_ESP_CONSOLE_UART_DEFAULT"]
                else:
                    defaults += ["CONFIG_SPIRAM_MODE_HEX", "CONFIG_SPIRAM_SPEED_80M",
                                 "CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG"]
                (board_dir / "sdkconfig.h").write_text(
                    "".join(f"#define {flag} 1\n" for flag in defaults) +
                    "#define CONFIG_ESP32P4_REV_MIN_FULL 300\n#define CONFIG_ESP32P4_REV_MAX_FULL 399\n")
                (Path(tmp) / "esp_flash.h").write_text(
                    '#include "esp_err.h"\nesp_err_t esp_flash_get_physical_size(void *, uint32_t *);\n')
                (Path(tmp) / "esp_psram.h").write_text(
                    "bool esp_psram_is_initialized(void);\nsize_t esp_psram_get_size(void);\n")
                memory = Path(__file__).resolve().parents[1] / "components" / "eg_memory"
                self.compile_and_run("memory_lifecycle_test.c",
                                     ("eg_resources", "eg_memory", "eg_lifecycle", "eg_events"),
                                     ("eg_resource_contract.c", "eg_resource_budget.c",
                                      memory / "eg_capacity.c", memory / "eg_capacity_idf.c",
                                      memory / "eg_memory_arena.c", memory.parent / "eg_events/eg_pressure.c",
                                      memory / "eg_memory_service.c", Path(tmp) / "eg_budget_generated.c"),
                                     (Path(tmp), board_dir), ("-include", str(Path(tmp) / "eg_adaptive_generated.h")))

    def compile_and_run(self, test, names, extra=(), include_dirs=(), flags=()):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            if os.environ.get("CI"):
                self.fail("Host C compiler is required in CI")
            self.skipTest("Host C compiler not installed")
        root = Path(__file__).resolve().parents[1]
        components = root / "components"
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("resources.exe" if os.name == "nt" else "resources")
            includes = [components / name / "include" for name in (*names, "eg_platform")] + list(include_dirs)
            sources = [components / name / (name + ".c") for name in names]
            sources.extend(components / "eg_resources" / source for source in extra)
            subprocess.run([
                cc, *flags, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                "-I", str(root / "tests/stubs"),
                *[arg for path in includes for arg in ("-I", str(path))],
                *map(str, sources), str(root / "tests" / test),
                "-o", str(exe),
            ], check=True)
            subprocess.run([str(exe)], check=True)
