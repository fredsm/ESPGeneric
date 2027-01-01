import copy
import json
from pathlib import Path
import tempfile
import unittest

from tools.board_profiles import ProfileError, memory_options, load_registry, resolve as resolve_board
from tools.build_selection import (
    generate, load_modules, load_presets, resolve, validate_catalog,
    validate_module, ROOT,
)


class BuildSelectionTests(unittest.TestCase):
    def setUp(self):
        self.modules = load_modules()
        self.presets = load_presets(self.modules)
        self.boards = load_registry()
        self.board = resolve_board(self.boards, target="esp32s3")

    def select(self, **kwargs):
        return resolve(self.modules, self.presets, self.board, **kwargs)

    def test_minimal_both_modes_and_targets(self):
        for target in ("esp32s3", "esp32p4"):
            for mode in ("board-specific", "generic-configurable"):
                board = resolve_board(self.boards, target=target)
                self.assertEqual(resolve(self.modules, self.presets, board, mode)["selected"], [])

    def test_all_reference_variants_and_module_combinations(self):
        fingerprints = set()
        for definition in self.boards.values():
            for variant in memory_options(definition):
                board = resolve_board(self.boards, definition["id"], variant["id"])
                for mode in ("board-specific", "generic-configurable"):
                    for preset in ("minimal", "diagnostics"):
                        for bits in range(8):
                            features = [name for bit, name in ((1, "diagnostics"), (2, "serial-console"))
                                        if bits & bit]
                            drivers = ["diagnostic-loopback"] if bits & 4 else []
                            result = resolve(self.modules, self.presets, board, mode, preset,
                                             features, drivers)
                            expected = set(features + drivers)
                            if preset == "diagnostics":
                                expected.update(("diagnostics", "diagnostic-loopback"))
                            if "diagnostic-loopback" in expected:
                                expected.add("diagnostics")
                            self.assertEqual(set(result["selected"]), expected)
                            self.assertNotIn(result["fingerprint"], fingerprints)
                            fingerprints.add(result["fingerprint"])

    def test_driver_deps(self):
        result = self.select(drivers=["diagnostic-loopback"])
        self.assertEqual(result["selected"], ["diagnostics", "diagnostic-loopback"])
        self.assertEqual(self.select(features=["diagnostics"])["selected"], ["diagnostics"])

    def test_preset_and_exclusion(self):
        self.assertEqual(self.select(preset="diagnostics")["selected"],
                         ["diagnostics", "diagnostic-loopback"])
        self.assertEqual(self.select(preset="diagnostics", excludes=["diagnostic-loopback"])["selected"],
                         ["diagnostics"])
        with self.assertRaisesRegex(ProfileError, "required module excluded"):
            self.select(preset="diagnostics", excludes=["diagnostics"])

    def test_mandatory_driver(self):
        self.board["required_drivers"] = ["diagnostic-loopback"]
        self.assertEqual(self.select()["selected"], ["diagnostics", "diagnostic-loopback"])
        with self.assertRaisesRegex(ProfileError, "mandatory board driver"):
            self.select(excludes=["diagnostic-loopback"])
        self.board["required_drivers"] = ["unknown"]
        with self.assertRaisesRegex(ProfileError, "unknown mandatory board driver"):
            self.select()

    def test_unknown_wrong_kind_and_duplicate(self):
        for kwargs in ({"drivers":["diagnostics"]}, {"features":["diagnostic-loopback"]},
                       {"features":["missing"]}, {"features":["diagnostics","diagnostics"]},
                       {"excludes":["missing"]}, {"mode":"invalid"}, {"preset":"invalid"},
                       {"drivers":["diagnostic-loopback"],"excludes":["diagnostic-loopback"]}):
            with self.subTest(kwargs=kwargs), self.assertRaises(ProfileError):
                self.select(**kwargs)

    def test_target_and_mode_constraints(self):
        self.modules["diagnostics"]["targets"] = ["esp32p4"]
        with self.assertRaisesRegex(ProfileError, "does not support"):
            self.select(drivers=["diagnostic-loopback"])
        self.modules["diagnostics"]["targets"] = ["esp32s3"]
        self.modules["diagnostics"]["modes"] = ["generic-configurable"]
        with self.assertRaisesRegex(ProfileError, "does not support"):
            self.select(features=["diagnostics"])
        self.assertEqual(self.select(mode="generic-configurable", features=["diagnostics"])["selected"],
                         ["diagnostics"])

    def test_board_capability_constraints(self):
        for hardware in ("verified-routing", "psram"):
            self.modules["diagnostics"]["hardware"] = [hardware]
            with self.assertRaisesRegex(ProfileError, "requires hardware"):
                self.select(features=["diagnostics"])
        self.modules["diagnostics"]["hardware"] = ["native-radio"]
        self.board = resolve_board(self.boards, target="esp32p4")
        with self.assertRaisesRegex(ProfileError, "requires hardware"):
            self.select(features=["diagnostics"])

    def test_cycle_and_missing_dependency(self):
        self.modules["diagnostics"]["requires"] = ["diagnostic-loopback"]
        with self.assertRaisesRegex(ProfileError, "circular dependency"):
            validate_catalog(self.modules)
        self.modules["diagnostics"]["requires"] = ["missing"]
        with self.assertRaisesRegex(ProfileError, "unknown module"):
            validate_catalog(self.modules)

    def test_conflict_one_sided(self):
        self.modules["diagnostics"]["conflicts"] = ["diagnostic-loopback"]
        with self.assertRaisesRegex(ProfileError, "conflicts"):
            self.select(drivers=["diagnostic-loopback"])
        self.assertEqual(self.select(features=["diagnostics"])["selected"], ["diagnostics"])

    def test_manifest_missing_component_bad_type(self):
        module = copy.deepcopy(self.modules["diagnostics"])
        module["component"] = "eg_nonexistent"
        with self.assertRaisesRegex(ProfileError, "missing implementation"):
            validate_module(module, "feature", ROOT)
        module["component"] = "eg_diagnostics"
        module["targets"] = [123]
        with self.assertRaisesRegex(ProfileError, "invalid list"):
            validate_module(module, "feature", ROOT)

    def test_generation_and_isolation(self):
        minimal = self.select()
        selected = self.select(drivers=["diagnostic-loopback"])
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory) / "generated" / "composition"
            generate(minimal, out)
            self.assertNotIn("EG_BUILD_HAS_", (out / "eg_features_generated.h").read_text())
            before = (out / "selection.json").read_text()
            generate(minimal, out)
            with self.assertRaisesRegex(ProfileError, "another feature configuration"):
                generate(selected, out)
            self.assertEqual((out / "selection.json").read_text(), before)
            out = Path(directory) / "selected" / "generated" / "composition"
            generate(selected, out)
            self.assertEqual(json.loads((out / "selection.json").read_text()), selected)
            self.assertIn("#define EG_BUILD_HAS_DIAGNOSTIC_LOOPBACK 1",
                          (out / "eg_features_generated.h").read_text())
            self.assertIn("eg_diagnostics;eg_diag_loopback",
                          (out / "selection.cmake").read_text())

    def test_determinism(self):
        a = self.select(features=["diagnostics"], drivers=["diagnostic-loopback"])
        b = self.select(features=["diagnostics"], drivers=["diagnostic-loopback"])
        self.assertEqual(a, b)
        self.assertNotEqual(a["fingerprint"], self.select(mode="generic-configurable",
                             features=["diagnostics"], drivers=["diagnostic-loopback"])["fingerprint"])


if __name__ == "__main__":
    unittest.main()
