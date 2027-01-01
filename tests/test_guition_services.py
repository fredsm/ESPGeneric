"""Run S3 and P4 HTTPS, automation and authenticated OTA on one owner task."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import ROOT, load_registry
from tools.build import load_configurations, resolve_request
from tools.build_selection import generate, load_modules, load_presets


class GuitionServicesTests(unittest.TestCase):
    def test_services(self):
        self.run_services("guition-p4-services-rev3")

    def test_adaptive_services(self):
        self.run_services("guition-p4-workload-demo")

    def test_s3_adaptive_services(self):
        self.run_services("devkitc-s3-workload-demo")

    def run_services(self, profile):
        boards, modules = load_registry(), load_modules()
        presets = load_presets(modules)
        config = load_configurations(boards, modules, presets)[profile]
        if "resources" in config:
            config["resources"]["buffers"]["https"] = dict(min_bytes=4, preferred_percent=10, max_bytes=68)
        board, selected = resolve_request(boards, modules, presets, config)
        target = board["target"]
        mhz = 240 if target == "esp32s3" else 400
        self.assertEqual(board["memory"]["flash_mb"], 16)
        self.assertTrue({"power", "automation-reference", "automation-persistence", "ota-console",
                         "ota-https", "management-https", "web-panel", "system-info"} <= set(selected["selected"]))
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ROOT / "components"
        names = ["eg_power", "eg_automation", "eg_automation_dispatch", "eg_automation_reference", "eg_automation_store",
                 "eg_automation_management", "eg_tools", "eg_reference_tools", "eg_capabilities", "eg_events",
                 "eg_config", "eg_management", "eg_management_auth", "eg_management_api", "eg_web_panel",
                 "eg_ota", "eg_ota_https", "eg_ota_activation", "eg_ota_management", "eg_ota_console"]
        includes = [ROOT / "tests" / d for d in ("services_stubs", "ota_https_stubs", "ota_stubs",
                    "http_stubs", "auth_stubs", "network_stubs", "stubs")]
        includes += [components / d / "include" for d in names + ["eg_board", "eg_platform", "eg_memory",
                     "eg_resources", "eg_system", "eg_addons", "eg_network", "eg_connectivity", "eg_lifecycle",
                     "eg_management_http", "eg_management_https", "eg_firmware_common"]]
        sources = [components / d / (d + ".c") for d in names]
        sources += [components / p for p in ("eg_power/eg_power_sleep.c", "eg_resources/eg_resources.c",
                    "eg_config/eg_config_automation_blob.c",
                    "eg_automation_management/eg_automation_console.c", "eg_ota/eg_ota_manifest.c",
                    "eg_ota_activation/eg_firmware_ab.c", "eg_firmware_common/eg_firmware.c",
                    "eg_management_http/eg_server.c", "eg_management_https/eg_https_native.c",
                    "eg_management_https/eg_https_exchange.c")]
        sources += [ROOT / "tests" / f for f in ("power_pm_stub.c", "automation_store_test.c", "ota_runtime_test.c",
                    "ota_https_runtime_test.c", "guition_services_test.c")]
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            generate(selected, out)
            options = []
            if "resources" in config:
                options = ["-include", str(out / "eg_adaptive_generated.h")]
                includes.append(components / "eg_system_diagnostics/include")
                sources += [out / "eg_budget_generated.c", ROOT / "tests/adaptive/pressure.c",
                            components / "eg_events/eg_pressure.c",
                            components / "eg_system_diagnostics/eg_system_diagnostics.c",
                            components / "eg_resources/eg_resource_budget.c",
                            components / "eg_resources/eg_resource_contract.c"]
            # Same linker names and trailing NUL as IDF EMBED_TXTFILES.
            asset = out / "page.S"
            asset.write_text('.data\n.global _binary_panel_ota_html_start, _binary_panel_ota_html_end\n'
                             '_binary_panel_ota_html_start:\n.incbin "components/eg_web_panel/panel_ota.html"\n'
                             '.byte 0\n_binary_panel_ota_html_end:\n')
            exe = out / "services"
            subprocess.run([cc, *options, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-DEG_SERVICES_TEST=1",
                            "-DCONFIG_PM_ENABLE=1", f"-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ={mhz}",
                            "-DEG_POWER_EXPLICIT_SLEEP=0", "-DCONFIG_SPIRAM=1", "-DEG_PANEL_OTA=1",
                            f"-DCONFIG_IDF_TARGET_{target.upper()}=1", f'-DTARGET_NAME="{target}"',
                            *["-I" + str(d) for d in [out] + includes], *map(str, sources),
                            str(asset), "-o", str(exe), "-lcrypto"], check=True, cwd=ROOT)
            for decision in ("accept", "reject"):
                with self.subTest(trial=decision):
                    frames = out / (decision + ".bin")
                    subprocess.run([str(exe), decision, str(frames)], check=True, timeout=20)
                    self.assertEqual(frames.stat().st_size, 5 * 41)
                    node = shutil.which("node")
                    if node:
                        subprocess.run([node, str(ROOT / "tests/web_panel_browser_test.js"),
                                        str(components / "eg_web_panel/panel_ota.html"), str(frames)],
                                       check=True, timeout=20)
