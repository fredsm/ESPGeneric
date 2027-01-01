import copy
import json
from pathlib import Path
import tempfile
import unittest

from tools.board_profiles import ProfileError, memory_options, generate, load_registry, resolve, validate_board


class BoardProfileTests(unittest.TestCase):
    def setUp(self):
        self.registry = load_registry()

    def test_registry_default_profiles(self):
        for target in ("esp32s3", "esp32p4"):
            profile = resolve(self.registry, target=target)
            self.assertEqual(profile["id"], f"generic-{target}")
            self.assertEqual(profile["memory"]["psram_mb"], 0)
            self.assertFalse(profile["routing_verified"])
            self.assertEqual(profile["assignable_pins"], [])

    def test_every_memory_variant(self):
        for board in self.registry.values():
            for memory in memory_options(board):
                with self.subTest(board=board["id"], variant=memory["id"]):
                    profile = resolve(self.registry, board["id"], memory["id"])
                    with tempfile.TemporaryDirectory() as directory:
                        out = Path(directory) / "generated" / "board"
                        generate(profile, out)
                        text = (out / "sdkconfig.board").read_text()
                        self.assertIn(f"CONFIG_ESPTOOLPY_FLASHSIZE_{memory['flash_mb']}MB=y", text)
                        self.assertEqual("CONFIG_SPIRAM=y" in text, memory["psram_mb"] > 0)
                        self.assertEqual(json.loads((out / "selection.json").read_text()), profile)

    def test_board_target_mismatch(self):
        with self.assertRaises(ProfileError):
            resolve(self.registry, "generic-esp32p4", target="esp32s3")

    def test_unknown_board_and_variant(self):
        for board, variant in [("not-a-board", ""), ("generic-esp32s3", "not-a-variant")]:
            with self.subTest(board=board, variant=variant), self.assertRaises(ProfileError):
                resolve(self.registry, board, variant)

    def test_invalid_schema_fields(self):
        for field, value in [("schema_version", 2), ("schema_version", True),
                             ("reserved_pins", [22]), ("reserved_pins", [7, 7]),
                             ("assignable_pins", [2]), ("required_drivers", ["bad driver"]),
                             ("init", "mystery"), ("default_variant", "unknown")]:
            board = copy.deepcopy(self.registry["generic-esp32s3"])
            board[field] = value
            with self.subTest(field=field, value=value), self.assertRaises(ProfileError):
                validate_board(board)

    def test_pin_conflict(self):
        board = copy.deepcopy(self.registry["generic-esp32s3"])
        board.update(routing_verified=True, reserved_pins=[5], assignable_pins=[5])
        with self.assertRaises(ProfileError):
            validate_board(board)

    def test_invalid_memory(self):
        board = copy.deepcopy(self.registry["generic-esp32p4"])
        board["memory_variants"][0].update(psram_mb=8, psram_mode="octal")
        with self.assertRaises(ProfileError):
            validate_board(board)

    def test_p4_native_radio_rejected(self):
        board = copy.deepcopy(self.registry["generic-esp32p4"])
        board["native_radio"] = True
        with self.assertRaises(ProfileError):
            validate_board(board)

    def test_duplicate_variant(self):
        board = copy.deepcopy(self.registry["generic-esp32s3"])
        board["memory_variants"].append(copy.deepcopy(board["memory_variants"][0]))
        with self.assertRaises(ProfileError):
            validate_board(board)

    def test_duplicate_json_and_board_id(self):
        board = self.registry["generic-esp32s3"]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name in ("one", "two"):
                path = root / name
                path.mkdir()
                (path / "board.json").write_text(json.dumps(board), encoding="utf-8")
            with self.assertRaises(ProfileError):
                load_registry(root)
            (root / "two" / "board.json").unlink()
            (root / "one" / "board.json").write_text('{"id":"one","id":"two"}', encoding="utf-8")
            with self.assertRaises(ProfileError):
                load_registry(root)

    def test_build_identity_and_stale_config(self):
        a = resolve(self.registry, "generic-esp32s3", "f4r0")
        b = resolve(self.registry, "generic-esp32s3", "f8r8-octal")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output = root / "generated" / "board"
            (root / "sdkconfig").write_text("stale")
            with self.assertRaises(ProfileError):
                generate(a, output)
            (root / "sdkconfig").unlink()
            generate(a, output)
            generate(a, output)
            before = (output / "selection.json").read_text()
            with self.assertRaises(ProfileError):
                generate(b, output)
            self.assertEqual((output / "selection.json").read_text(), before)


if __name__ == "__main__":
    unittest.main()
