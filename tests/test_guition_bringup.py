"""Stage 12: fail-closed Guition bring-up profiles without hardware side effects."""
import copy
from pathlib import Path
import tempfile
import unittest

from tools.board_profiles import ProfileError, generate, load_registry, resolve, validate_board
from tools.build import load_configurations, resolve_request, build_relative
from tools.build_selection import load_modules, load_presets
from tools.ci_matrix import load_cases, choose

BOARD = "guition-jc4880p443c-i-w-y"


class GuitionBringupTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.boards = load_registry()
        cls.modules = load_modules()
        cls.presets = load_presets(cls.modules)
        cls.configs = load_configurations(cls.boards, cls.modules, cls.presets)

    def test_no_physical_bindings_or_mandatory_modules(self):
        board = self.boards[BOARD]
        self.assertFalse(board["routing_verified"])
        self.assertFalse(board["native_radio"])
        self.assertEqual(set(board["reserved_pins"]), set(range(55)))
        for field in ("assignable_pins", "required_drivers", "interfaces", "devices", "input_only_pins"):
            self.assertEqual(board[field], [])
        self.assertNotIn("companion", board)
        for variant in board["memory_variants"]:
            self.assertEqual((variant["flash_mb"], variant["psram_mb"], variant["psram_mode"]), (16, 0, "none"))

    def test_distinct_silicon_families_use_only_existing_console(self):
        builds = []
        with tempfile.TemporaryDirectory() as directory:
            for family, minimum, maximum in (("rev0-1", 1, 199), ("rev3", 300, 399)):
                request = self.configs["guition-p4-bringup-" + family]
                board, composition = resolve_request(self.boards, self.modules, self.presets, request)
                self.assertEqual(composition["selected"], ["serial-console"])
                builds.append(build_relative(board, composition))
                out = Path(directory) / family / "generated" / "board"
                generate(board, out)
                sdk = (out / "sdkconfig.board").read_text()
                guard = (out / "eg_board_generated.h").read_text()
                self.assertIn(f"CONFIG_ESP32P4_REV_MIN_{minimum}=y", sdk)
                self.assertIn(f"CONFIG_ESP32P4_REV_MIN_FULL != {minimum} || CONFIG_ESP32P4_REV_MAX_FULL != {maximum}", guard)
                self.assertEqual("CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y" in sdk, family == "rev0-1")
                self.assertEqual("# CONFIG_ESP32P4_SELECTS_REV_LESS_V3 is not set" in sdk, family == "rev3")
                self.assertNotIn("CONFIG_SPIRAM=y", sdk)
                other = resolve(self.boards, BOARD, "f16r0-" + ("rev3" if family == "rev0-1" else "rev0-1"))
                with self.assertRaises(ProfileError):
                    generate(other, out)
            self.assertNotEqual(*builds)
            # Legacy P4 and S3 defaults remain entirely free of this opt-in selector.
            for target in ("esp32p4", "esp32s3"):
                out = Path(directory) / target / "generated" / "board"
                generate(resolve(self.boards, target=target), out)
                self.assertNotIn("ESP32P4_REV_MIN", (out / "sdkconfig.board").read_text())

    def test_revision_is_p4_v2_only_and_closed(self):
        board = copy.deepcopy(self.boards[BOARD])
        board["memory_variants"][0]["p4_revision_family"] = "unknown"
        with self.assertRaises(ProfileError):
            validate_board(board)
        board = copy.deepcopy(self.boards["generic-esp32s3"])
        board["memory_variants"][0]["p4_revision_family"] = "rev3"
        with self.assertRaises(ProfileError):
            validate_board(board)
        board = copy.deepcopy(self.boards["esp32-s3-devkitc-1-v1-1-n16r8"])
        board["memory_variants"][0]["p4_revision_family"] = "rev3"
        with self.assertRaises(ProfileError):
            validate_board(board)

    def test_ci_cases_do_not_expand_permanent_fast_baseline(self):
        rows, modules = load_cases()
        expected = {"guition-bringup-rev0-1", "guition-bringup-rev3"}
        self.assertEqual({r["case"] for r in rows if r["board"] == BOARD}, expected)
        fast, _, _ = choose(rows, modules, "fast")
        self.assertFalse(expected & {r["case"] for r in fast})
        affected, _, _ = choose(rows, modules, "fast", paths=[f"boards/guition/{BOARD}/board.json"])
        self.assertTrue(expected <= {r["case"] for r in affected})
        self.assertEqual({r["target"] for r in affected}, {"esp32s3", "esp32p4"})


if __name__ == "__main__":
    unittest.main()
