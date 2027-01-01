"""Offline migration, identity, inheritance and firmware enablement checks."""
import copy
import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from tools.board_profiles import (EARLY_GUITION, GUITION, ROOT, ProfileError, generate, load_registry,
                                  memory_options, resolve, validate_board)
from tools.build import (build_relative, check_existing_identity, load_configurations, main, native_arguments,
                         request_for, resolve_request, validate_profile)
from tools.build_selection import load_modules, load_presets
from tools.ota_profile import compatibility_id

S3 = "esp32-s3-devkitc-1-v1-1-n16r8"
EV = "esp32-p4-function-ev-board-v1-5-2"


class PhysicalProfiles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.boards = load_registry()
        cls.modules = load_modules()
        cls.presets = load_presets(cls.modules)
        cls.configs = load_configurations(cls.boards, cls.modules, cls.presets)

    def resolve_profile(self, profile):
        return resolve_request(self.boards, self.modules, self.presets, profile)

    def test_inventory_and_legacy_mapping(self):
        mapping = {
            S3: ["f16r0", "f16r8-octal"], EV: ["f16r0"],
            GUITION: ["f16r0-rev3", "f16r32-hex-rev3"], EARLY_GUITION: ["f16r0-rev0-1"]
        }
        for name, labels in mapping.items():
            board = self.boards[name]
            self.assertEqual(board["schema_version"], 3)
            self.assertNotIn("default_variant", board)
            self.assertNotIn("memory_variants", board)
            self.assertEqual([m["id"] for m in memory_options(board)], labels)
            for label in labels:
                selected = resolve(self.boards, name, label)
                request = request_for(selected, "board-specific", "minimal", [], [], [])
                self.assertEqual(request["schema_version"], 2)
                self.assertNotIn("variant", request)
                self.assertEqual(self.resolve_profile(request)[0], selected)
                self.assertEqual(resolve(self.boards, name, enable_psram=request["enable_psram"]), selected)
        self.assertEqual(resolve(self.boards, GUITION, "f16r0-rev0-1"),
                         resolve(self.boards, EARLY_GUITION))
        self.assertNotEqual(resolve(self.boards, GUITION)["fingerprint"],
                            resolve(self.boards, EARLY_GUITION)["fingerprint"])

    def test_switch_changes_build_and_ota_identity_only(self):
        for name in (S3, GUITION):
            profile = request_for(resolve(self.boards, name), "board-specific", "minimal", ["ota"], [], [])
            off, a = self.resolve_profile(profile)
            on, b = self.resolve_profile(dict(profile, enable_psram=True))
            self.assertEqual(off["fingerprint"], on["fingerprint"])
            self.assertEqual(off["installed_memory"], on["installed_memory"])
            self.assertEqual(off["memory"]["psram_mb"], 0)
            self.assertEqual(on["memory"]["psram_mb"], on["installed_memory"]["psram_mb"])
            self.assertNotEqual(build_relative(off, a), build_relative(on, b))
            self.assertNotEqual(a["fingerprint"], b["fingerprint"])
            self.assertNotEqual(compatibility_id(a), compatibility_id(b))
            with tempfile.TemporaryDirectory() as tmp:
                build = Path(tmp)
                out = build / "generated/board"
                generate(off, out)
                header = (out / "eg_board_generated.h").read_text()
                self.assertIn("#define EG_BOARD_PSRAM_MB 0", header)
                self.assertIn(f'#define EG_BOARD_INSTALLED_PSRAM_MB {on["memory"]["psram_mb"]}', header)
                with self.assertRaises(ProfileError):
                    check_existing_identity(build, on, b)
                with self.assertRaises(ProfileError):
                    generate(on, out)
                self.assertIn("-DESPGENERIC_MEMORY=" + off["memory"]["id"],
                              native_arguments(build, off, profile, "build"))

    def test_unknown_absent_and_incompatible(self):
        with self.assertRaises(ProfileError):
            validate_board(dict(self.boards[GUITION], required_drivers=["gpio"]))
        for name in (EV, EARLY_GUITION):
            self.assertIsNone(self.boards[name]["installed_memory"]["psram_mb"])
            with self.assertRaises(ProfileError):
                resolve(self.boards, name, enable_psram=True)
        for memory in ({"psram_mb": 8, "psram_mode": "hex"}, {"psram_mb": True},
                       {"psram_status": "unknown"}, {"psram_mb": None}, {"flash_mb": 32}):
            board = copy.deepcopy(self.boards[S3])
            board["installed_memory"].update(memory)
            with self.assertRaises(ProfileError):
                validate_board(board)
        board = copy.deepcopy(self.boards[S3])
        board["installed_memory"].update(psram_mb=0, psram_mode="none")
        validate_board(board)
        with self.assertRaises(ProfileError):
            resolve({S3: board}, S3, enable_psram=True)
        for key in ("memory_variants", "default_variant"):
            with self.assertRaises(ProfileError):
                validate_board(dict(board, **{key: []}))
        with self.assertRaises(ProfileError):
            resolve(self.boards, S3, "f16r0", enable_psram=True)
        with self.assertRaises(ProfileError):
            resolve(self.boards, "generic-esp32s3", enable_psram=True)
        p = self.configs["guition-p4-services-rev3"]
        for invalid in (dict(p, enable_psram=1), dict(p, variant="f16r0"), dict(p, enable_psram=None)):
            with self.assertRaises(ProfileError):
                validate_profile(invalid)

    def test_cli_and_named_profiles_agree(self):
        for name, switch, config in ((S3, "off", "devkitc-s3-minimal"),
                                     (S3, "on", "devkitc-s3-psram"),
                                     (EV, "off", "function-ev-p4-minimal")):
            with tempfile.TemporaryDirectory() as tmp:
                path = Path(tmp) / "profile.json"
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(main(["--board", name, "--psram", switch,
                                           "--validate", "--save-profile", str(path)]), 0)
                saved = json.loads(path.read_text())
                self.assertEqual(self.resolve_profile(saved), self.resolve_profile(self.configs[config]))
                self.assertEqual(saved["enable_psram"], switch == "on")
                self.assertNotIn("variant", saved)

    def test_shared_fields_are_isolated_and_checked_even_when_unused(self):
        boards = load_registry()
        boards[GUITION]["reserved_pins"].clear()
        self.assertEqual(len(boards[EARLY_GUITION]["reserved_pins"]), 55)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "shared").mkdir()
            (root / "board.json").write_text(json.dumps(boards[S3]))
            for field in ("reserved_pin", "installed_memory", "p4_revision_family"):
                (root / "shared/unused.json").write_text(json.dumps({field: []}))
                with self.assertRaisesRegex(ProfileError, "invalid shared hardware fields"):
                    load_registry(root)

    def test_shared_resolution_and_rejection(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "shared").mkdir()
            (root / "child").mkdir()
            def write(path, data):
                (root / path).write_text(json.dumps(data), encoding="utf-8")
            original = self.boards[S3]
            leaf = {k:original[k] for k in ("schema_version", "id", "name", "installed_memory")}
            parent = {k:v for k,v in original.items() if k not in leaf}
            base = {"target":parent.pop("target")}
            write("child/board.json", dict(leaf, extends="parent"))
            write("shared/parent.json", dict(parent, extends="base"))
            with self.assertRaises(ProfileError):
                load_registry(root)
            write("shared/base.json", base)
            self.assertEqual(resolve(load_registry(root), S3), resolve(self.boards, S3))
            write("shared/base.json", dict(base, extends="parent"))
            with self.assertRaises(ProfileError):
                load_registry(root)
            write("shared/base.json", base)
            for update in ({"target":"esp32p4"}, {"reserved_pins":[]}, {"extends":"../base"}):
                write("child/board.json", {**leaf,"extends":"parent",**update})
                with self.assertRaises(ProfileError):
                    load_registry(root)
            write("child/board.json", dict(leaf, extends="parent"))
            write("shared/parent.json", dict(parent, extends="base", reserved_pins=[4]))
            with self.assertRaises(ProfileError):
                load_registry(root)
            write("shared/parent.json", dict(parent, extends="base", routing_reference="updated reference"))
            self.assertNotEqual(resolve(load_registry(root), S3)["fingerprint"],
                                resolve(self.boards, S3)["fingerprint"])

    def test_old_saved_profiles_resolve_to_current_selection(self):
        for ident in ("guition-p4-bringup-rev0-1", "guition-p4-bringup-rev3",
                      "guition-p4-psram-rev3", "guition-p4-services-rev3"):
            request = self.configs[ident]
            board, selection = self.resolve_profile(request)
            legacy = dict(request, schema_version=1, board=GUITION, variant=board["memory"]["id"])
            del legacy["enable_psram"]
            self.assertEqual(self.resolve_profile(legacy), (board, selection))
            self.assertIn("-DESPGENERIC_BOARD=" + board["id"],
                          native_arguments(ROOT, board, legacy, "build"))
