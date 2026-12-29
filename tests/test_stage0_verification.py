"""Stage 0 release gate regressions, without invoking ESP-IDF."""
import json
from pathlib import Path
import tempfile
import unittest

from tools.board_profiles import ROOT, ProfileError, load_registry, read_json
from tools.build import REQUIRED_ARTIFACTS, report_artifacts, resolve_request
from tools.build_selection import load_modules, load_presets
from tools.verify_stage0 import parse_size_report, evaluate_budget, verify_artifacts, verify_flash_args


class Stage0VerificationTests(unittest.TestCase):
    def setUp(self):
        boards, modules = load_registry(), load_modules()
        self.request = {"schema_version": 1, "board": "generic-esp32s3", "variant": "f4r0",
                        "mode": "board-specific", "preset": "minimal",
                        "features": [], "drivers": [], "exclude": []}
        self.board, self.selection = resolve_request(boards, modules, load_presets(modules), self.request)
        self.budgets = read_json(ROOT / "profiles/stage-0-budgets.json")

    def test_size_parser_and_budget(self):
        text = "\u2502 DIRAM \u2502 48,879 \u2502 14.3 \u2502 292881 \u2502 341760 \u2502\nTotal image size: 168843 bytes (.bin may be padded larger)\n"
        actual = parse_size_report(text)
        actual["bin"] = 168960
        self.assertTrue(evaluate_budget(self.budgets, self.board, self.selection, "minimal", actual)["passed"])
        actual["diram"] += 2049
        self.assertFalse(evaluate_budget(self.budgets, self.board, self.selection, "minimal", actual)["passed"])
        for invalid in ("", text + text, text.replace("DIRAM", "IRAM")):
            with self.assertRaises(ProfileError):
                parse_size_report(invalid)
        with self.assertRaises(ProfileError):
            evaluate_budget(self.budgets, self.board, self.selection, "configurable", actual)

    def test_budget_identity_and_reference_psram(self):
        actual = {"image": 169000, "bin": 169128, "diram": 48879}
        wrong = dict(self.board, id="not-the-generic-board")
        with self.assertRaises(ProfileError):
            evaluate_budget(self.budgets, wrong, self.selection, "minimal", actual)
        request = dict(self.request, board="esp32-s3-devkitc-1-v1-1-n16r8",
                       variant="f16r8-octal")
        boards, modules = load_registry(), load_modules()
        board, selection = resolve_request(boards, modules, load_presets(modules), request)
        self.assertTrue(evaluate_budget(self.budgets, board, selection, "reference-psram", actual)["passed"])
        with self.assertRaises(ProfileError):
            evaluate_budget(self.budgets, board, selection, "reference-minimal", actual)
        with self.assertRaises(ProfileError):
            evaluate_budget(self.budgets, dict(board, id="generic-esp32s3"),
                            selection, "reference-psram", actual)

    def test_stage6_final_regression_fence(self):
        ref = self.budgets["stage6_final_reference"]
        self.assertEqual(len(ref["measurements"]), 26)
        for key, actual in ref["measurements"].items():
            target, case = key.split("/")
            entry = self.budgets["cases"][key]
            board = {"id": entry.get("board", "generic-" + target),
                     "target": target, "memory": {"id": entry["variant"]}}
            selection = {"mode": entry["mode"], "selected": entry["selected"]}
            report = evaluate_budget(self.budgets, board, selection, case, actual)
            self.assertTrue(report["passed"], key)
            for metric, limit in report["limit"].items():
                self.assertEqual(limit, min(entry["limit"][metric], actual[metric]+ref["growth"][metric]))
                self.assertFalse(evaluate_budget(self.budgets, board, selection, case,
                                                dict(actual, **{metric: limit+1}))["passed"])
        for target in ("esp32s3", "esp32p4"):
            headless = self.budgets["cases"][target+"/stage6-headless-complete"]["selected"]
            ui = self.budgets["cases"][target+"/stage6-ui-complete"]["selected"]
            self.assertNotIn("display", headless)
            self.assertNotIn("ui-manager", headless)
            self.assertIn("tool-console", headless)
            self.assertIn("reference-tools", headless)
            self.assertIn("display-scanout", ui)
            self.assertIn("reference-tools", ui)
            self.assertNotIn("serial-console", ui)

    def test_stage7_final_regression_fence(self):
        ref = self.budgets["stage7_final_reference"]
        self.assertEqual(len(ref["measurements"]), 18)
        for key, actual in ref["measurements"].items():
            target, case = key.split("/")
            entry = self.budgets["cases"][key]
            board = {"id": entry.get("board", "generic-" + target),
                     "target": target, "memory": {"id": entry["variant"]}}
            selection = {"mode": entry["mode"], "selected": entry["selected"]}
            report = evaluate_budget(self.budgets, board, selection, case, actual)
            self.assertTrue(report["passed"], key)
            for metric, limit in report["limit"].items():
                self.assertEqual(limit, min(entry["limit"][metric], actual[metric]+ref["growth"][metric]))
                self.assertFalse(evaluate_budget(self.budgets, board, selection, case,
                                                dict(actual, **{metric: limit+1}))["passed"], key)
        # Explicitly retain the failed P4 measurement and reject growth past
        # the corrected allowance; do not change the S3 or preceding gates.
        p4 = self.budgets["cases"]["esp32p4/peripheral-tools"]
        self.assertEqual(p4["baseline"], {"bin":256704, "diram":69314, "image":256378})
        self.assertEqual(ref["measurements"]["esp32p4/peripheral-tools"],
                         {"bin":301584, "diram":80994, "image":301236})

    def test_stage8_final_regression_fence(self):
        ref = self.budgets["stage8_final_reference"]
        self.assertEqual(ref["run"], 52466861542)
        cases = {k for k in self.budgets["cases"] if
                 k.split("/")[1].startswith(("management", "system-services", "system-time", "web-panel", "remote-management"))}
        self.assertEqual(len(cases), 42)
        self.assertEqual(set(ref["measurements"]), cases)
        self.assertEqual(ref["growth"], {"bin":4096, "image":4096, "diram":512})
        for key, actual in ref["measurements"].items():
            target, case = key.split("/")
            entry = self.budgets["cases"][key]
            board = {"id":entry.get("board", "generic-"+target), "target":target,
                     "memory":{"id":entry["variant"]}}
            selection = {"mode":entry["mode"], "selected":entry["selected"]}
            report = evaluate_budget(self.budgets, board, selection, case, actual)
            self.assertTrue(report["passed"], key)
            for metric, limit in report["limit"].items():
                self.assertEqual(limit, min(entry["limit"][metric], actual[metric]+ref["growth"][metric]))
                self.assertFalse(evaluate_budget(self.budgets, board, selection, case,
                                                dict(actual, **{metric:limit+1}))["passed"], key)

    def test_stage8_closure_compositions(self):
        from tools.board_profiles import resolve
        from tools.build_selection import resolve as select
        boards, modules = load_registry(), load_modules()
        presets = load_presets(modules)
        refs = self.budgets["stage8_closure_reference"]["measurements"]
        for target in ("esp32s3", "esp32p4"):
            for case in ("stage8-local-complete", "stage8-network-panel"):
                entry = self.budgets["cases"][target+"/"+case]
                board = resolve(boards, entry.get("board", "generic-"+target), entry["variant"])
                drivers = [x for x in entry["selected"] if modules[x]["kind"]=="driver"]
                features = [x for x in entry["selected"] if modules[x]["kind"]=="feature"]
                chosen = select(modules, presets, board, entry["mode"], features=features, drivers=drivers)
                self.assertEqual(sorted(chosen["selected"]), entry["selected"])
                self.assertEqual(board["memory"]["psram_mb"], 0)
                selected = set(chosen["selected"])
                self.assertFalse(selected & {"display","touch","input","ui-manager","wifi-hosted","ble-native"})
                self.assertTrue({"management-tools","management-storage","system-time","serial-console"} <= selected)
                local = case.endswith("local-complete")
                base = "management-local" if local else ("wifi-native" if target=="esp32s3" else "ethernet-native")
                self.assertEqual(entry["baseline"], refs[target+"/"+base])
                if local:
                    self.assertFalse(selected & {"connectivity","network","management-api","management-auth","management-http","management-https","web-panel"})
                    self.assertTrue({"tool-console","management-local"} <= selected)
                else:
                    self.assertTrue({base,"network","management-https","web-panel"} <= selected)
                    self.assertLess(entry["limit"]["bin"], 1024*1024)
                self.assertEqual(entry["reference_run"], 52466861542)

    def test_stage9_final_regression_fence(self):
        ref = self.budgets["stage9_final_reference"]
        cases = {k for k in self.budgets["cases"] if k.split("/")[1].startswith("automation")
                 and not k.endswith("/automation-management-serial")}
        self.assertEqual(len(cases), 22)
        self.assertEqual(set(ref["measurements"]), cases)
        self.assertEqual(set(ref["measurement_runs"]), cases)
        self.assertEqual(ref["growth"], {"bin":2048, "image":2048, "diram":128})
        for key, actual in ref["measurements"].items():
            target, case = key.split("/")
            entry = self.budgets["cases"][key]
            board = {"id":entry.get("board", "generic-"+target), "target":target,
                     "memory":{"id":entry["variant"]}}
            selection = {"mode":entry["mode"], "selected":entry["selected"]}
            self.assertIn(ref["measurement_runs"][key], (52566408194,52572484596,52575494946,52579041462))
            report = evaluate_budget(self.budgets, board, selection, case, actual)
            self.assertTrue(report["passed"], key)
            for metric, limit in report["limit"].items():
                self.assertEqual(limit, min(entry["limit"][metric], actual[metric]+ref["growth"][metric]))
                self.assertFalse(evaluate_budget(self.budgets, board, selection, case,
                                                dict(actual, **{metric:limit+1}))["passed"], key)

    def test_flash_map_guards(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            args = {"flash_files": {"0x0": "bootloader/bootloader.bin",
                                    "0x8000": "partition_table/partition-table.bin",
                                    "0x10000": "espgeneric.bin"},
                    "flash_settings": {"flash_mode": "dio", "flash_size": "4MB"},
                    "extra_esptool_args": {"chip": "esp32s3"}}
            path = root / "flasher_args.json"
            path.write_text(json.dumps(args))
            verify_flash_args(root, self.board)
            args["flash_files"]["0x110000"] = "settings.bin"
            path.write_text(json.dumps(args))
            with self.assertRaises(ProfileError):
                verify_flash_args(root, self.board)
            args["flash_files"].pop("0x110000")
            args["extra_esptool_args"]["chip"] = "esp32p4"
            path.write_text(json.dumps(args))
            with self.assertRaises(ProfileError):
                verify_flash_args(root, self.board)

    def test_manifest_digest_and_duplicate_rejection(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            for relative in REQUIRED_ARTIFACTS:
                path = root / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                if relative == "generated/board/selection.json":
                    path.write_text(json.dumps(self.board))
                elif relative == "generated/composition/selection.json":
                    path.write_text(json.dumps(self.selection))
                else:
                    path.write_bytes(b"test")
            report = report_artifacts(root, self.board, self.selection, self.request)
            verify_artifacts(root, self.board, self.selection)
            (root / "espgeneric.bin").write_bytes(b"TEST")
            with self.assertRaises(ProfileError):
                verify_artifacts(root, self.board, self.selection)
            (root / "espgeneric.bin").write_bytes(b"test")
            report["artifacts"].append(report["artifacts"][0])
            (root / "artifacts.json").write_text(json.dumps(report))
            with self.assertRaises(ProfileError):
                verify_artifacts(root, self.board, self.selection)
