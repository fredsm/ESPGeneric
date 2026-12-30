"""Test bounded HTTPS OTA adapter with native API fault stubs."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import ROOT
from tools.ci_matrix import load_cases, choose, key


class OtaHttpsTests(unittest.TestCase):
    def test_selection(self):
        cases, modules = load_cases()
        rows, mode, _ = choose(cases, modules, "fast", paths=["features/ota-https/manifest.json"])
        self.assertEqual(mode, "fast")
        self.assertEqual(len(rows), 10 + sum(r['group'] == 'ota' for r in cases))
        for target in ("esp32s3", "esp32p4"):
            self.assertTrue({target + "/" + c for c in ("ota", "ota-storage-flash", "ota-https")}
                            <= set(map(key, rows)))

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        comp = ROOT / "components"
        includes = [ROOT / "tests" / s for s in ("ota_https_stubs", "ota_stubs", "network_stubs", "stubs")]
        includes += [comp / c / "include" for c in ("eg_ota_https", "eg_ota", "eg_network", "eg_connectivity", "eg_events", "eg_capabilities", "eg_platform")]
        for target in ("ESP32S3", "ESP32P4"):
            with self.subTest(target=target), tempfile.TemporaryDirectory() as tmp:
                out = Path(tmp) / ("https.exe" if os.name == "nt" else "https")
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                "-DCONFIG_IDF_TARGET_" + target + "=1", "-DEG_FIRMWARE_SD_TRANSPORT=1", *["-I" + str(p) for p in includes],
                                str(ROOT / "tests/ota_https_runtime_test.c"),
                                str(comp / "eg_ota_https/eg_ota_https.c"), "-o", str(out)], check=True)
                subprocess.run([str(out)], check=True)
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                "-DCONFIG_IDF_TARGET_" + target + "=1", "-DEG_DISCOVERY_ONLY=1",
                                "-DEG_FIRMWARE_SD_TRANSPORT=1", *["-I" + str(p) for p in includes],
                                "-c", str(comp / "eg_ota_https/eg_ota_https.c"),
                                "-o", str(Path(tmp)/"single.o")], check=True)
