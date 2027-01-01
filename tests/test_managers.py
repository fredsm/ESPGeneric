"""Phase 15 import boundary and native fixture coverage. C state tests run in the replay job."""
import struct
import unittest

from simulator.import_layout import convert
from tools.ci_matrix import choose, key, load_cases


class ManagerTests(unittest.TestCase):
    def test_callisto_mapping_and_isolation(self):
        data = (b"home.swipe_left.stack = shortcuts, time, system\n"
                b"home.swipe_up = tools\nhome.swipe_down = quick_controls\n"
                b"tools.order = Wait milliseconds, Free heap bytes, Uptime seconds\n"
                b"tools.hide = Free heap bytes\nshortcuts.tools = Uptime seconds\n"
                b"shortcuts.grid = 3x2\nquick.controls = wifi, brightness\n"
                b"tool.enabled = false\npermissions = admin\n")
        wire, skipped = convert(data)
        self.assertEqual(len(wire), 94)
        self.assertEqual(wire[:4], b"EM\x01\0")
        self.assertEqual([name for _, name in skipped], ["tool.enabled", "permissions"])
        self.assertEqual(wire[8:20], struct.pack("<HBBHBBHBB", 3, 0, 0, 2, 1, 0, 1, 2, 0))
        self.assertEqual(wire[72:79], bytes([0, 1, 2, 3, 0, 3, 2]))
        self.assertEqual(wire[82:84], bytes([1, 0]))
        self.assertEqual(sorted(wire[82:]), list(range(12)))
        self.assertNotIn(b"admin", wire)

    def test_bad_or_ambiguous_layout(self):
        for raw in (b"", b"\0", b"a"*8193, b"bad line", b"shortcuts.grid=0x7",
                    b"tools.hide=a\ntools.hide=b", b"\xff"):
            with self.subTest(raw=raw[:30]), self.assertRaises(ValueError):
                convert(raw)

    def test_management_fixture_gates(self):
        cases, modules = load_cases()
        selected, _, _ = choose(cases, modules, "fast", paths=["features/ui-managers/manifest.json"])
        targets = {key(row) for row in selected if row["case"] == "ui-managers-fixture"}
        self.assertEqual(targets, {f"esp32{chip}/ui-managers-fixture" for chip in ("s3", "p4")})
        for row in cases:
            if row["case"] == "ui-managers-fixture":
                self.assertTrue({"ui-shell", "ui-managers", "tool-console", "serial-console"}
                                <= set(row["expect"].split(",")))
                self.assertFalse(row["publish"])
            if row["case"] in ("minimal", "stage6-headless-complete", "ui-shell-fixture"):
                self.assertNotIn("ui-managers", row["expect"])
