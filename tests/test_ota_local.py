"""Trusted source and real Storage Manager integration for local OTA."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select
from tools.ci_matrix import load_cases, choose, key


class OtaLocalTests(unittest.TestCase):
    def test_selection(self):
        cases, modules = load_cases()
        presets = load_presets(modules)
        rows, mode, _ = choose(cases, modules, "fast", paths=["features/ota-local/manifest.json"])
        self.assertEqual(mode, "fast")
        self.assertEqual(len(rows), 10 + sum(r['group'] == 'ota' for r in cases))
        for target in ("esp32s3", "esp32p4"):
            self.assertTrue({target + "/" + c for c in ("ota", "ota-storage-flash", "ota-https", "ota-local", "ota-stream")}
                            <= set(map(key, rows)))
            board = resolve(load_registry(), target=target)
            self.assertEqual(select(modules, presets, board, "board-specific", features=["ota-stream"])["selected"],
                             ["ota", "ota-stream"])
            for driver in ("storage-flash", "storage-sdspi", "storage-sdmmc"):
                self.assertEqual(set(select(modules, presets, board, "generic-configurable",
                                            features=["ota-local"], drivers=[driver])["selected"]),
                                 {"ota", "ota-local", "ota-stream", "storage", driver})

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        comp = ROOT / "components"
        names = ("eg_storage", "eg_ota_stream", "eg_ota_local", "eg_capabilities", "eg_events")
        includes = [ROOT / "tests/ota_stubs", ROOT / "tests/stubs"]
        includes += [comp / c / "include" for c in (*names, "eg_ota", "eg_platform")]
        sources = [comp / c / (c + ".c") for c in names] + [comp / "eg_storage/eg_fs.c"]
        for target in ("ESP32S3", "ESP32P4"):
            with self.subTest(target=target), tempfile.TemporaryDirectory() as tmp:
                out = Path(tmp) / ("local.exe" if os.name == "nt" else "local")
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                "-DCONFIG_IDF_TARGET_" + target + "=1",
                                *["-I" + str(p) for p in includes],
                                str(ROOT / "tests/ota_local_runtime_test.c"), *map(str, sources),
                                "-o", str(out)], check=True)
                subprocess.run([str(out)], check=True)
