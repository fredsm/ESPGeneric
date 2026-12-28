"""Battery provider, board metadata and native calibrated ADC tests."""
import copy
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools import build_selection
from tools.board_profiles import load_registry, resolve, validate_board, ProfileError
from tools.board_bindings import generate_bindings, CONSOLE_PINS

ROOT = Path(__file__).resolve().parents[1]


class BatteryTests(unittest.TestCase):
    def test_selection_and_board_validation(self):
        modules, boards = build_selection.load_modules(), load_registry()
        presets = build_selection.load_presets(modules)
        self.assertTrue(all("battery_adc" not in board for board in boards.values()))
        for target, adc in (("esp32s3", 5), ("esp32p4", 20)):
            generic = resolve(boards, target=target)
            self.assertEqual(build_selection.resolve(modules, presets, generic,
                             drivers=["battery-adc"])["selected"], ["power", "battery", "battery-adc"])
            self.assertEqual(build_selection.resolve(modules, presets, generic,
                             features=["battery"])["selected"], ["power", "battery"])
            self.assertTrue(build_selection.power_sleep_supported(["power", "battery", "battery-adc"]))
            self.assertIn("EG_BOARD_HAS_BATTERY_ADC 0", generate_bindings(generic))
            b = copy.deepcopy(boards["generic-"+target])
            b.update(schema_version=2, routing_verified=True, identity=dict(manufacturer="Test only",
                     model="Synthetic", revision="1"), routing_reference="Synthetic test only",
                     reserved_pins=sorted(CONSOLE_PINS[target]), assignable_pins=[adc, 11],
                     input_only_pins=[adc, 11], interfaces=[], devices=[],
                     battery_adc=dict(pin=adc, external_pin=11, divider_num=2, divider_den=1,
                                      max_mv=4400, low_mv=3500, critical_mv=3200,
                                      external_active_low=False, battery_on_inactive=True))
            validate_board(b)
            self.assertIn("EG_BOARD_HAS_BATTERY_ADC 1", generate_bindings(b))
            self.assertIn(".external_pin = 11", generate_bindings(b))
            for change in (dict(pin=11),dict(external_pin=adc),dict(divider_den=0),
                           dict(divider_num=1),dict(low_mv=3200),dict(max_mv=5000),
                           dict(external_pin=None),dict(battery_on_inactive=1)):
                bad=copy.deepcopy(b)
                bad["battery_adc"].update(change)
                with self.assertRaises(ProfileError):
                    validate_board(bad)
            bad=copy.deepcopy(b)
            bad["input_only_pins"]=[]
            with self.assertRaises(ProfileError):
                validate_board(bad)
            bad=copy.deepcopy(b)
            bad["devices"]=[dict(id="overlap",kind="gpio",driver="gpio",pin=adc,
                                  direction="input",initial=None,pull="none",active_low=False)]
            with self.assertRaises(ProfileError):
                validate_board(bad)

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        components=["eg_battery","eg_battery_adc","eg_capabilities","eg_resources","eg_events",
                    "eg_board","eg_system","eg_platform"]
        includes=["-I"+str(ROOT/"tests/stubs")]+[
            "-I"+str(ROOT/"components"/c/"include") for c in components]
        sources=[ROOT/"tests/battery_runtime_test.c"]+[
            ROOT/"components"/c/(c+".c") for c in components[:5]]
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)/("battery.exe" if os.name=="nt" else "battery")
            for target in (0,1):
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                                f"-DTEST_P4={target}",*includes,*map(str,sources),"-o",str(out)],check=True)
                subprocess.run([str(out)],check=True)
