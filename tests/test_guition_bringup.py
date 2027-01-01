"""Stage 12: fail-closed Guition bring-up profiles without hardware side effects."""
import copy
from pathlib import Path
import tempfile
import unittest

from tools.board_profiles import EARLY_GUITION, memory_options, ProfileError, generate, load_registry, resolve, validate_board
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
        self.assertNotIn("default_variant", board)
        self.assertNotIn("memory_variants", board)
        self.assertEqual(board["installed_memory"]["psram_mb"], 32)
        for variant in memory_options(board):
            expected = (16, 32, "hex") if variant["id"] == "f16r32-hex-rev3" else (16, 0, "none")
            self.assertEqual((variant["flash_mb"], variant["psram_mb"], variant["psram_mode"]), expected)

    def test_rev3_psram_is_a_separate_opt_in_build(self):
        base = resolve_request(self.boards, self.modules, self.presets, self.configs["guition-p4-bringup-rev3"])
        board, composition = resolve_request(self.boards, self.modules, self.presets,
                                             self.configs["guition-p4-psram-rev3"])
        self.assertNotEqual(build_relative(*base), build_relative(board, composition))
        self.assertEqual(composition["selected"], ["serial-console"])
        self.assertEqual(board["memory"]["psram_mb"], 32)
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory) / "generated" / "board"
            generate(board, out)
            sdk = (out / "sdkconfig.board").read_text().splitlines()
            for key in ("ESP32P4_REV_MIN_300", "ESP_CONSOLE_USB_SERIAL_JTAG", "SPIRAM",
                        "SPIRAM_MODE_HEX", "SPIRAM_BOOT_INIT", "SPIRAM_SPEED_80M"):
                self.assertIn(f"CONFIG_{key}=y", sdk)
            with self.assertRaises(ProfileError):
                generate(base[0], out)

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
                self.assertIn("CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y", sdk)
                self.assertNotIn("CONFIG_ESP_CONSOLE_UART_DEFAULT=y", sdk)
                self.assertIn("!defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)", guard)
                other = resolve(self.boards, BOARD, "f16r0-" + ("rev3" if family == "rev0-1" else "rev0-1"))
                with self.assertRaises(ProfileError):
                    generate(other, out)
            self.assertNotEqual(*builds)
            # Legacy P4 and S3 defaults remain entirely free of this opt-in selector.
            for target in ("esp32p4", "esp32s3"):
                out = Path(directory) / target / "generated" / "board"
                generate(resolve(self.boards, target=target), out)
                self.assertNotIn("ESP32P4_REV_MIN", (out / "sdkconfig.board").read_text())

    def test_usb_console_is_isolated_from_uart_builds(self):
        legacy = copy.deepcopy(self.boards[BOARD])
        del legacy["primary_console"]
        for variant in memory_options(legacy):
            previous = resolve({BOARD: legacy}, BOARD, variant["id"])
            current = resolve(self.boards, BOARD, variant["id"])
            self.assertNotEqual(previous["fingerprint"], current["fingerprint"])
        with tempfile.TemporaryDirectory() as directory:
            for name in self.boards:
                if name in (BOARD, EARLY_GUITION):
                    continue
                out = Path(directory) / name
                generate(resolve(self.boards, name), out)
                self.assertNotIn("CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG", (out / "sdkconfig.board").read_text())

    def test_reject_invalid_console_or_verified_routing_override(self):
        for value in (None, "usb", True):
            with self.assertRaises(ProfileError):
                validate_board(dict(self.boards[BOARD], primary_console=value))
        with self.assertRaises(ProfileError):
            validate_board(dict(self.boards[BOARD], routing_verified=True))

    def test_revision_is_p4_only_and_closed(self):
        board = copy.deepcopy(self.boards[BOARD])
        board["p4_revision_family"] = "unknown"
        with self.assertRaises(ProfileError):
            validate_board(board)
        board = copy.deepcopy(self.boards["generic-esp32s3"])
        board["memory_variants"][0]["p4_revision_family"] = "rev3"
        with self.assertRaises(ProfileError):
            validate_board(board)
        board = copy.deepcopy(self.boards["esp32-s3-devkitc-1-v1-1-n16r8"])
        board["p4_revision_family"] = "rev3"
        with self.assertRaises(ProfileError):
            validate_board(board)

    def test_service_profile_has_no_physical_providers(self):
        board, composition = resolve_request(self.boards, self.modules, self.presets,
                                             self.configs["guition-p4-services-rev3"])
        self.assertEqual(board["memory"]["id"], "f16r32-hex-rev3")
        self.assertFalse(board["routing_verified"])
        self.assertTrue({"web-panel", "management-https", "management-auth", "automation-dispatch",
                         "automation-persistence", "ota-activation", "ota-management", "power",
                         "system-diagnostics"} <= set(composition["selected"]))
        self.assertFalse(any(m["kind"] == "driver" for m in composition["modules"]))

    def test_ci_cases_do_not_expand_permanent_fast_baseline(self):
        rows, modules = load_cases()
        expected = {"guition-bringup-rev0-1", "guition-bringup-rev3",
                    "guition-psram-rev3", "guition-services-rev3"}
        self.assertEqual({r["case"] for r in rows if r["board"] in (BOARD, EARLY_GUITION)}, expected)
        for r in rows:
            if r["board"] in (BOARD, EARLY_GUITION):
                config = self.configs[r["case"].replace("guition-", "guition-p4-")]
                board, _ = resolve_request(self.boards, self.modules, self.presets, config)
                self.assertEqual((r["board"], r["variant"]), (board["id"], board["memory"]["id"]))
                self.assertEqual(r["features"].split(","), sorted(config["features"]))
        fixture = next(r for r in rows if r["case"] == "portrait-sd-fixture")
        self.assertNotIn(fixture["board"], self.boards)
        self.assertFalse(fixture["publish"])
        fast, _, _ = choose(rows, modules, "fast")
        self.assertFalse(expected & {r["case"] for r in fast})
        affected, _, _ = choose(rows, modules, "fast", paths=["boards/shared/guition-jc4880p443c.json"])
        self.assertTrue(expected <= {r["case"] for r in affected})
        self.assertEqual({r["target"] for r in affected}, {"esp32s3", "esp32p4"})


if __name__ == "__main__":
    unittest.main()
