"""Offline feature boundaries and the Catima staging contract."""
from pathlib import Path
import json
import os
import subprocess
import tempfile
import unittest
import zipfile

from simulator.prepare_catima_import import prepare
from tools.board_profiles import ROOT, resolve, validate_board
from tools.build_selection import load_modules, load_presets, resolve as select
from tools.ci_matrix import load_cases


class PrivateToolsTests(unittest.TestCase):
    def test_variants(self):
        modules = load_modules()
        presets = load_presets(modules)
        for chip, lcd in (("esp32s3", "lcd-rgb"), ("esp32p4", "lcd-dsi")):
            raw = json.loads((ROOT / f"tests/fixtures/gps-ui-{chip}.json").read_text())
            validate_board(raw)
            board = resolve({raw["id"]: raw}, raw["id"], raw["default_variant"])
            for features in ([], ["device-lock"], ["vault"], ["idwallet"], ["vault", "idwallet"]):
                result = select(modules, presets, board, "generic-configurable", features=features,
                                drivers=[lcd, "touch-capacitive", "backlight-pwm", "storage-flash"])
                chosen = set(result["selected"])
                self.assertEqual("device-lock" in chosen, bool(features))
                self.assertEqual(chosen & {"vault", "idwallet"}, set(features) - {"device-lock"})
                self.assertFalse(chosen & {"gps-tools", "gps-offline"})
        rows = [r for r in load_cases()[0] if r["case"] == "private-ui-fixture"]
        self.assertEqual({r["target"] for r in rows}, {"esp32s3", "esp32p4"})
        for row in rows:
            self.assertTrue({"device-lock", "vault", "idwallet", "gps-offline"} <= set(row["expect"].split(",")))
            self.assertFalse(row["publish"])

    def test_private_buffers(self):
        from tools.resource_config import validate_resources, generated_resources
        category = dict(min_bytes=16384, max_bytes=98304, preferred_percent=15,
                        members={"vault": dict(min_bytes=8192, max_bytes=32768, preferred_percent=40)})
        pools = {"buffers": {"private": category}}
        validate_resources(pools, {"device-lock", "vault"})
        self.assertIn('"vault"', generated_resources(pools))
        with tempfile.TemporaryDirectory() as work:
            rules = Path(work) / "rules.c"
            rules.write_text(generated_resources(pools))
            lock = ROOT / "components/eg_lock"
            resources = ROOT / "components/eg_resources"
            exe = Path(work) / "exchange.exe"
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-DEG_PRIVATE_CONFIG",
                            "-I", lock / "include", "-I", resources / "include", rules,
                            ROOT / "tests/private_exchange.c", lock / "eg_lock.c",
                            resources / "eg_resource_contract.c", resources / "eg_resource_budget.c",
                            "-lcrypto", "-pthread", "-o", exe], check=True)
            for step in range(3):
                subprocess.run([exe, str(step)], cwd=work, check=True, timeout=30)
        with self.assertRaises(ValueError):
            validate_resources(pools, {"device-lock"})
        category["members"]["vault"]["max_bytes"] = 98305
        with self.assertRaises(ValueError):
            validate_resources(pools, {"device-lock", "vault"})

    def test_staging(self):
        with tempfile.TemporaryDirectory() as folder:
            source, dest = Path(folder, "test.zip"), Path(folder, "catima.csv")
            with zipfile.ZipFile(source, "w") as z:
                z.writestr("catima.csv", '2\n\nstore,cardid,note\n"Shop, A",001,"two\nlines"\n')
            self.assertEqual(prepare(source, dest), 1)
            self.assertIn('"Shop, A",001', dest.read_text())
            with self.assertRaises(FileExistsError):
                prepare(source, dest)
            for name in ("../escape", "/root", "abc/../../out"):
                with zipfile.ZipFile(source, "w") as z:
                    z.writestr("catima.csv", "store,cardid\na,1")
                    z.writestr(name, "x")
                with self.assertRaises(ValueError):
                    prepare(source, dest)
