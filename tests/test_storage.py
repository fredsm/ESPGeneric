"""Host storage lifecycle tests; no actual filesystem or hardware."""
import hashlib
import os
import struct
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import ProfileError, load_registry, resolve, read_json
from tools.verify_composition import verify_partitions
from tools.build_selection import load_modules, load_presets, resolve as select, generate

ROOT = Path(__file__).resolve().parents[1]


class StorageTests(unittest.TestCase):
    def test_storage_selection_and_isolation(self):
        registry = load_registry()
        modules = load_modules()
        presets = load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            for mode in ("board-specific", "generic-configurable"):
                board = resolve(registry, target=target)
                self.assertEqual(select(modules, presets, board, mode)["selected"], [])
                self.assertEqual(select(modules, presets, board, mode,
                                        features=["storage", "serial-console"])["selected"],
                                 ["serial-console", "storage"])
                composition = select(modules, presets, board, mode, features=["storage"])
                self.assertEqual(composition["selected"], ["storage"])
                self.assertEqual(select(modules, presets, board, mode,
                                        drivers=["storage-flash"])["selected"],
                                 ["storage", "storage-flash"])
                self.assertEqual(select(modules, presets, board, mode,
                                        drivers=["storage-sdspi"])["selected"],
                                 ["storage", "storage-sdspi"])
                self.assertEqual(select(modules, presets, board, mode,
                                        drivers=["storage-flash", "storage-sdspi"])["selected"],
                                 ["storage", "storage-flash", "storage-sdspi"])
                for drivers, selected in (
                    (["storage-sdmmc"], ["storage", "storage-sdmmc"]),
                    (["storage-flash", "storage-sdmmc"], ["storage", "storage-flash", "storage-sdmmc"]),
                    (["storage-sdspi", "storage-sdmmc"], ["storage", "storage-sdmmc", "storage-sdspi"]),
                ):
                    self.assertEqual(select(modules, presets, board, mode,
                                            drivers=drivers)["selected"], selected)
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode,
                           drivers=["storage-flash", "storage-sdspi", "storage-sdmmc"])
                with self.assertRaises(ProfileError):
                    select(modules, presets, board, mode,
                           drivers=["storage-flash"], excludes=["storage"])
                with tempfile.TemporaryDirectory() as temp:
                    out = Path(temp)
                    generate(composition, out)
                    self.assertIn("EG_BUILD_HAS_STORAGE 1",
                                  (out / "eg_features_generated.h").read_text())

    def test_flash_partition_isolation(self):
        def entry(name, typ, subtype, offset, size):
            return struct.pack("<HBBII16sI", 0x50AA, typ, subtype, offset, size,
                               name.encode(), 0)
        base = b"".join((entry("nvs", 1, 2, 0x9000, 0x6000),
                         entry("phy_init", 1, 1, 0xf000, 0x1000),
                         entry("factory", 0, 0, 0x10000, 0x100000),
                         entry("eg_config", 1, 2, 0x110000, 0x3000)))
        data = entry("eg_data", 1, 0x81, 0x113000, 0x100000)
        def table(raw):
            return (raw + b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(raw).digest()).ljust(0xC00, b"\xff")
        verify_partitions(table(base), False, 4)
        verify_partitions(table(base + data), True, 4)
        for raw, selected, capacity in ((base, True, 4), (base + data, False, 4),
                (base + data, True, 2), (base + data + data, True, 4),
                (base + entry("eg_data", 1, 0x81, 0x110000, 0x100000), True, 4)):
            with self.assertRaises(ProfileError):
                verify_partitions(table(raw), selected, capacity)

    def test_partition_checksum_and_padding(self):
        # Valid layout is independently tested above. Tampering with the
        # checksum or hiding a second entry after it must fail.
        entries = b"".join(struct.pack("<HBBII16sI", 0x50AA, typ, sub, off, size,
                                        name.encode(), 0)
                           for name, typ, sub, off, size in (
                               ("nvs", 1, 2, 0x9000, 0x6000),
                               ("phy_init", 1, 1, 0xf000, 0x1000),
                               ("factory", 0, 0, 0x10000, 0x100000),
                               ("eg_config", 1, 2, 0x110000, 0x3000)))
        good = (entries + b"\xeb\xeb" + b"\xff" * 14 +
                hashlib.md5(entries).digest()).ljust(0xC00, b"\xff")
        verify_partitions(good, False, 4)
        for invalid in (entries, good[:-1],
                        good[:144] + bytes([good[144] ^ 1]) + good[145:],
                        good[:160] + entries[:32] + good[192:],
                        entries.ljust(0xC00, b"\xff")):
            with self.assertRaises(ProfileError):
                verify_partitions(invalid, False, 4)

    def test_stage2_storage_size_gates(self):
        budgets = read_json(ROOT / "profiles/stage-0-budgets.json")
        reference = budgets["stage2_storage_reference"]["measurements"]
        keys = {key for key in budgets["cases"] if "/storage" in key}
        self.assertEqual(len(keys), 16)
        self.assertEqual(set(reference), keys)
        for key in keys:
            for metric, value in reference[key].items():
                limit = budgets["cases"][key]["limit"][metric]
                margin = 512 if metric == "diram" else (2048 if key.endswith("/storage") else 4096)
                self.assertLessEqual(value, limit)
                self.assertLessEqual(limit, value + margin)

    def test_flash_runtime(self):
        self._run_runtime("flash_runtime_test.c", flash=True)

    def test_sdspi_runtime(self):
        self._run_runtime("sdspi_runtime_test.c", sdspi=True)

    def test_sd_media_isolation(self):
        self._run_runtime("sd_media_isolation_test.c", sd_media=True)

    def test_sdmmc_runtime(self):
        self._run_runtime("sdmmc_runtime_test.c", sdmmc=True)
        self._run_runtime("sdmmc_runtime_test.c", sdmmc=True, ldo=True)

    def test_storage_runtime(self):
        self._run_runtime("storage_runtime_test.c")

    def test_persistence_runtime(self):
        self._run_runtime("persistence_runtime_test.c")

    def test_filesystem_runtime(self):
        self._run_runtime("filesystem_runtime_test.c")

    def _run_runtime(self, source, flash=False, sdspi=False, sdmmc=False, sd_media=False, ldo=False):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            if os.environ.get("CI"):
                self.fail("Host C compiler is required in CI")
            self.skipTest("Host C compiler not installed")
        components = ROOT / "components"
        names = ("eg_storage", "eg_capabilities", "eg_lifecycle", "eg_events")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("storage.exe" if os.name == "nt" else "storage")
            includes = [components / name / "include" for name in (*names, "eg_platform")]
            sources = [components / name / (name + ".c") for name in names]
            sources += [components / "eg_storage" / name for name in ("eg_fs.c", "eg_persist.c")]
            if flash or sdspi or sdmmc or sd_media:
                includes += [ROOT / "tests/flash_stubs", components / "eg_storage_fat/include"]
                sources.append(components / "eg_storage_fat/eg_storage_fat.c")
            if flash:
                includes.append(components / "eg_storage_flash/include")
                sources.append(components / "eg_storage_flash/eg_storage_flash.c")
            if sdspi or sdmmc or sd_media:
                includes.append(components / "eg_storage_sd_media/include")
                sources.append(components / "eg_storage_sd_media/eg_storage_sd_media.c")
            if sdspi or sdmmc:
                includes += [components / "eg_board/include", components / "eg_resources/include"]
                sources.append(components / "eg_resources/eg_resources.c")
                driver = "eg_storage_sdspi" if sdspi else "eg_storage_sdmmc"
                includes.append(components / driver / "include")
                sources.append(components / driver / (driver + ".c"))
            subprocess.run([
                cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                *(["-DEG_SDMMC_LDO4=1"] if ldo else []),
                "-I", str(ROOT / "tests/stubs"),
                *[arg for path in includes for arg in ("-I", str(path))],
                *map(str, sources), str(ROOT / "tests" / source),
                "-o", str(exe),
            ], check=True)
            if sdmmc:
                for scenario in (('p4', 'ldo-stop') if ldo else ('s3', 'p4', 'init-fail')):
                    subprocess.run([str(exe), scenario], check=True)
            elif sdspi:
                for scenario in ('free-fail', 'reset-fail'):
                    subprocess.run([str(exe), scenario], check=True)
            else:
                subprocess.run([str(exe)], check=True)
