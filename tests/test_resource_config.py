"""Firmware resource settings through both resolver entry points."""
import contextlib
import copy
import io
import json
from pathlib import Path
import tempfile
import unittest

from tools.board_profiles import load_registry, ProfileError
from tools.build import (build_relative, load_configurations, main, native_arguments,
                         resolve_request, validate_profile)
from tools.build_selection import generate, load_modules, load_presets, main as generate_main
from tools.resource_config import validate_resources, UINT64_MAX


class ResourceConfiguration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.boards = load_registry()
        cls.modules = load_modules()
        cls.presets = load_presets(cls.modules)
        cls.catalog = load_configurations(cls.boards, cls.modules, cls.presets)

    def resolve(self, request):
        return resolve_request(self.boards, self.modules, self.presets, request)

    def test_build_and_native_round_trip(self):
        for name in ("devkitc-s3-budget-demo", "guition-p4-budget-demo"):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                request = dict(self.catalog[name])
                del request["id"]
                p = root / "input.json"
                p.write_text(json.dumps(request))
                saved = root / "firmware-input.json"
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(main(["--profile", str(p), "--save-profile", str(saved),
                                           "--validate"]), 0)
                self.assertEqual(json.loads(saved.read_text()), request)
                board, selection = self.resolve(request)
                self.assertIn("-DESPGENERIC_RESOURCE_PROFILE=" + str(saved),
                              native_arguments(root, board, request, "build"))
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(generate_main(["--board", board["id"], "--variant", selection["variant"],
                        "--features", ",".join(request["features"]), "--resource-profile", str(saved),
                        "--out", str(root)]), 0)
                with contextlib.redirect_stderr(io.StringIO()):
                    self.assertEqual(generate_main(["--board", board["id"], "--variant", selection["variant"],
                        "--features", ",".join(request["features"]), "--mode", "generic-configurable",
                        "--resource-profile", str(saved), "--out", str(root / "mismatch")]), 1)
                out = root / "composition"
                self.assertEqual(json.loads((out / "selection.json").read_text()), selection)
                source = (out / "eg_budget_generated.c").read_text()
                self.assertIn("EG_POOL_PSRAM", source)
                self.assertIn('"system-info"', source)
                self.assertNotIn("rules_internal", source)
                del request["resources"]
                other, legacy = self.resolve(request)
                self.assertEqual(board, other)
                self.assertNotEqual(build_relative(board, selection), build_relative(other, legacy))
                self.assertEqual(self.resolve(dict(request, resources={}))[1], legacy)
                with self.assertRaises(ProfileError):
                    generate(legacy, out)

    def test_invalid_members_and_bounds(self):
        profile = self.catalog["devkitc-s3-budget-demo"]
        for change in ({"min_count": 1}, {"min_bytes": True}, {"max_bytes": 0},
                       {"priority": 256}, {"mandatory": 1}, {"preferred_percent": 101},
                       {"preferred_percent": 0.5}, {"min_bytes": -1}, {"max_bytes": UINT64_MAX+1},
                       {"mandatory": True, "min_bytes": 0}):
            p = copy.deepcopy(profile)
            p["resources"]["psram"]["diagnostics"].update(change)
            with self.assertRaises(ProfileError):
                validate_profile(p)
        for change in ({"enable_psram": False}, {"features": ["serial-console"]},
                       {"resources": None}, {"resources": {"dma": {}}}):
            with self.assertRaises(ProfileError):
                self.resolve(dict(profile, **change))
        p = copy.deepcopy(profile)
        pools = p["resources"]["psram"]
        pools["other"] = pools["diagnostics"]
        with self.assertRaises(ProfileError):
            self.resolve(p)

    def test_mandatory_and_count_limits(self):
        rule = dict(min_count=2, max_count=3, preferred_percent=0, mandatory=True)
        category = dict(rule, members={"a": rule, "b": rule})
        with self.assertRaises(ProfileError):
            validate_resources({"handles": {"files": category}})
        category["max_count"] = 4
        validate_resources({"handles": {"files": category}})
        p = copy.deepcopy(self.catalog["devkitc-s3-budget-demo"])
        p["resources"]["psram"]["diagnostics"].update(
            min_bytes=9*1048576, max_bytes=10*1048576, mandatory=True)
        with self.assertRaises(ProfileError):
            self.resolve(p)
        p["board"] = self.catalog["guition-p4-budget-demo"]["board"]
        self.resolve(p)

    def test_memory_reserves_and_missing_psram(self):
        p = copy.deepcopy(self.catalog["devkitc-s3-budget-demo"])
        pool = p["resources"]["psram"]
        self.assertTrue(self.resolve(p)[1]["optional_psram"])
        pool["diagnostics"]["members"]["system-info"]["mandatory"] = True
        self.assertNotIn("optional_psram", self.resolve(p)[1])
        for reserve in (-1, True, 1.5, 8 * 1048576, 1 << 32):
            pool["reserve_bytes"] = reserve
            with self.assertRaises(ProfileError):
                self.resolve(p)
        with self.assertRaises(ProfileError):
            validate_resources({"internal": {"reserve_bytes": 5}})
        with self.assertRaises(ProfileError):
            validate_resources({"queue": {"reserve_bytes": 5, "tools": {}}})

    def test_legacy_without_and_with_settings(self):
        p = self.catalog["s3-minimal"]
        _, original = self.resolve(p)
        self.assertNotIn("resources", original)
        settings = {"queue": {"events": {"min_count": 0, "preferred_percent": 0, "max_count": 0}}}
        _, configured = self.resolve(dict(p, resources=settings))
        self.assertEqual(configured["resources"], settings)
