"""Offline Stage 12M-O integration using the paired production drivers."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import read_json, resolve, validate_board, ProfileError
from tools.build_selection import load_modules, load_presets, resolve as select

ROOT = Path(__file__).resolve().parents[1]


class CoexistTests(unittest.TestCase):
    def test_paired_selection(self):
        fixture = read_json(ROOT / "tests/fixtures/paired-sd-c6.json")
        self.assertEqual(fixture["companion"], "esp32c6-sdio-slot1")
        self.assertTrue({14, 15, 16, 17, 18, 19, 54} <= set(fixture["reserved_pins"]))
        validate_board(fixture)
        board = resolve({fixture["id"]: fixture}, fixture["id"])
        modules = load_modules()
        result = select(modules, load_presets(modules), board, drivers=["wifi-hosted", "storage-sdmmc"])
        self.assertEqual(set(result["selected"]), {"network", "connectivity", "wifi-hosted",
                                                   "storage", "storage-sdmmc"})
        sd = next(i for i in fixture["interfaces"] if i["kind"] == "sdmmc")
        self.assertEqual(sd["instance"], 0)
        self.assertEqual(sd["io_ldo"], 4)
        del sd["io_ldo"]
        sd["instance"] = 1
        with self.assertRaisesRegex(ProfileError, "reserves SDMMC"):
            validate_board(fixture)
        sd["instance"] = 0
        fixture["reserved_pins"].remove(54)
        with self.assertRaises(ProfileError):
            validate_board(fixture)

    def test_linked_paths(self):
        from tools.verify_sdmmc_pair import check_calls
        targets = ("sdmmc_host_init_slot", "sdmmc_host_deinit_slot", "sdmmc_card_init",
                   "sdmmc_host_do_transaction")
        lines = []
        for name in targets:
            lines.extend([f"400 <__wrap_{name}>:", f" 404: jal 500 <{name}>",
                          "600 <mmc_mount>:", f" 604: jal 400 <__wrap_{name}>",
                          "700 <eh_host_port_sdio_init>:", f" 704: jal 400 <__wrap_{name}>"])
        trace = "\n".join(lines)
        check_calls(trace)
        for bad in (trace.replace("704: jal 400 <__wrap_", "704: jal 400 <"),
                    trace.replace("eh_host_port_sdio_init", "unknown"),
                    trace + "\n 708: jal 800 <sdmmc_host_deinit>"):
            with self.assertRaises(ProfileError):
                check_calls(bad)

    def test_indirect_callbacks(self):
        from tools.verify_sdmmc_pair import check_tables
        names = ["sdmmc_host_do_transaction", "sdmmc_host_deinit_slot"]
        symbols = names + ["__wrap_" + name for name in names]
        addresses = {name: bytes([i]) * 4 for i, name in enumerate(symbols, 1)}
        pair = b"".join(addresses["__wrap_" + name] for name in names)
        tables = {"eh_host_port_sdio.c.obj": pair, "eg_storage_sdmmc.c.obj": pair}
        check_tables(tables, addresses)
        for obj in tables:
            for data in (b"", pair[::-1], pair + addresses[names[0]], pair + addresses[names[1]]):
                with self.assertRaises(ProfileError):
                    check_tables({**tables, obj: data}, addresses)

    def test_paired_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components = ROOT / "components"
        names = ["eg_wifi_native", "eg_connectivity", "eg_capabilities", "eg_events", "eg_storage",
                 "eg_storage_sdmmc", "eg_storage_sd_media", "eg_storage_fat", "eg_resources", "eg_lifecycle"]
        includes = [ROOT / "tests" / d for d in ("coexist_stubs", "wifi_stubs", "network_stubs", "stubs", "flash_stubs")]
        includes += [components / d / "include" for d in names + ["eg_platform", "eg_board", "eg_network"]]
        sources = [components / d / (d + ".c") for d in names]
        sources += [components / "eg_storage" / f for f in ("eg_fs.c", "eg_persist.c")]
        sources += [components / "eg_resources/eg_sdmmc_shared.c", ROOT / "tests/wifi_runtime_test.c",
                    ROOT / "tests/sdmmc_runtime_test.c"]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "coexist"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-DEG_WIFI_HOSTED=1",
                            "-DCONFIG_ESP_WIFI_SOFTAP_SUPPORT=0", "-DEG_SDMMC_SHARED=1", "-DEG_SDMMC_LDO4=1",
                            *["-I" + str(d) for d in includes], *map(str, sources),
                            "-Wl,--wrap=sdmmc_host_init_slot", "-Wl,--wrap=sdmmc_host_deinit_slot",
                            "-Wl,--wrap=sdmmc_host_deinit", "-Wl,--wrap=sdmmc_card_init",
                            "-Wl,--wrap=sdmmc_host_do_transaction", "-pthread", "-D_XOPEN_SOURCE=700",
                            "-o", str(binary)], check=True)
            for case in ("sd-first", "wifi-first", "wifi-rollback", "sd-slot-fail", "wifi-slot-fail",
                         "count", "sd-stop", "wifi-stop", "wifi-hidden-stop", "transport-fault"):
                with self.subTest(case=case):
                    subprocess.run([str(binary), case], check=True, timeout=20)
