"""Run Guition HTTPS, automation and authenticated OTA on one owner task."""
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
        boards, modules = load_registry(), load_modules()
        presets = load_presets(modules)
        config = load_configurations(boards, modules, presets)["guition-p4-services-rev3"]
        board, selected = resolve_request(boards, modules, presets, config)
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
            # Same linker names and trailing NUL as IDF EMBED_TXTFILES.
            asset = out / "page.S"
            asset.write_text('.data\n.global _binary_panel_ota_html_start, _binary_panel_ota_html_end\n'
                             '_binary_panel_ota_html_start:\n.incbin "components/eg_web_panel/panel_ota.html"\n'
                             '.byte 0\n_binary_panel_ota_html_end:\n')
            exe = out / "services"
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-DEG_SERVICES_TEST=1",
                            "-DCONFIG_PM_ENABLE=1", "-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=400",
                            "-DEG_POWER_EXPLICIT_SLEEP=0", "-DCONFIG_SPIRAM=1", "-DEG_PANEL_OTA=1", "-DCONFIG_IDF_TARGET_ESP32P4=1", '-DTARGET_NAME="esp32p4"',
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
