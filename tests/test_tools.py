"""Headless tool catalog and independent composition gates."""
import os
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from tools.board_profiles import load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

ROOT = Path(__file__).resolve().parents[1]


class ToolTests(unittest.TestCase):
    def test_selection(self):
        modules, boards = load_modules(), load_registry()
        presets = load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            board = resolve(boards, target=target)
            for mode in ("board-specific", "generic-configurable"):
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["tool-runtime"])["selected"], ["tool-runtime"])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["tool-console"])["selected"],
                                 ["serial-console", "tool-runtime", "tool-console"])
        self.assertTrue(power_sleep_supported(["power", "tool-runtime"]))
        self.assertTrue(power_sleep_supported(["power", "tool-runtime", "storage", "connectivity"]))
        self.assertFalse(power_sleep_supported(["power", "tool-runtime", "serial-console"]))

    def test_budget_cli_case(self):
        result = subprocess.run([sys.executable, "-m", "tools.verify_stage0", "--help"],
                                cwd=ROOT, check=True, capture_output=True, text=True)
        self.assertIn("tool-runtime", result.stdout)
        self.assertIn("tool-services", result.stdout)
        self.assertIn("tool-console", result.stdout)

    def test_tool_size_gates(self):
        budgets = json.loads((ROOT / "profiles/stage-0-budgets.json").read_text())
        reference = budgets["stage4_power_reference"]
        for target in ("esp32s3", "esp32p4"):
            key = target + "/tool-services"
            entry = budgets["cases"][key]
            self.assertEqual(entry["selected"], ["connectivity", "power", "storage", "tool-runtime"])
            self.assertEqual(entry["baseline"], reference["measurements"][target + "/power"])
            self.assertEqual(entry["reference_run"], reference["run"])
            for metric in ("image", "bin", "diram"):
                self.assertEqual(entry["limit"][metric] - entry["baseline"][metric],
                                 1024 if metric == "diram" else 16384)
            console = budgets["cases"][target + "/tool-console"]
            self.assertEqual(console["selected"], ["serial-console", "tool-console", "tool-runtime"])
            self.assertEqual(console["baseline"], budgets["cases"][target + "/configurable"]["baseline"])
            for metric in ("image", "bin", "diram"):
                self.assertEqual(console["limit"][metric] - console["baseline"][metric],
                                 2048 if metric == "diram" else 16384)
            prior = budgets["stage6_tool_reference"]["measurements"][target + "/tool-runtime"]
            for metric, value in prior.items():
                self.assertLessEqual(value, budgets["cases"][target + "/tool-runtime"]["limit"][metric])

    def test_runtime(self):
        self.compile_runtime("tools_runtime_test.c")

    def test_execution(self):
        self.compile_runtime("tool_execution_test.c")

    def test_invocation_and_console(self):
        self.compile_runtime("tool_invocation_test.c", console=True)

    def compile_runtime(self, filename, console=False):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_tools", "eg_capabilities", "eg_lifecycle", "eg_events", "eg_resources", "eg_platform"]
        includes = ["-I" + str(ROOT / "tests/stubs"), "-I" + str(ROOT / "main")] + ["-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests" / filename] + [
            ROOT / "components" / c / (c + ".c") for c in components[:-1]]
        if console:
            includes += ["-I" + str(ROOT / "components" / c / "include") for c in ("eg_console", "eg_tool_console")]
            sources += [ROOT / "components/eg_tool_console/eg_tool_console.c"]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("tools.exe" if os.name == "nt" else "tools")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                            *includes, *map(str, sources), "-o", str(binary)], check=True)
            subprocess.run([str(binary)], check=True)

    def test_shared_services(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ["eg_tools", "eg_capabilities", "eg_events", "eg_resources",
                      "eg_power", "eg_connectivity", "eg_storage", "eg_platform", "eg_system"]
        includes = ["-I" + str(ROOT / "tests/stubs"), "-I" + str(ROOT / "main")] + [
            "-I" + str(ROOT / "components" / c / "include") for c in components]
        sources = [ROOT / "tests/tool_services_test.c", ROOT / "tests/power_pm_stub.c",
                   ROOT / "components/eg_storage/eg_fs.c"] + [
            ROOT / "components" / c / (c + ".c") for c in components[:-2]]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / ("services.exe" if os.name == "nt" else "services")
            for target, maximum in (("ESP32S3", 240), ("ESP32P4", 360)):
                with self.subTest(target=target):
                    subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                    "-DEG_BUILD_HAS_STORAGE=1", "-DEG_BUILD_HAS_CONNECTIVITY=1",
                                    "-DEG_BUILD_HAS_POWER=1", "-DCONFIG_PM_ENABLE=1",
                                    f"-DCONFIG_IDF_TARGET_{target}=1",
                                    f"-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ={maximum}",
                                    *includes, *map(str, sources), "-o", str(binary)], check=True)
                    subprocess.run([str(binary)], check=True)
