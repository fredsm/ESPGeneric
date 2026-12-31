"""Synthetic routing fixtures; never registered as physical boards."""
import copy
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools.board_bindings import CONSOLE_PINS, generate_bindings
from tools.board_profiles import ProfileError, load_registry, validate_board, resolve, generate
from tools import build_selection

ROOT = Path(__file__).resolve().parents[1]


def fixture(target):
    board = copy.deepcopy(load_registry()["generic-" + target])
    board.update(schema_version=2, id="fixture-" + target, routing_verified=True,
                 identity={"manufacturer": "Test only", "model": "Synthetic", "revision": "1"},
                 routing_reference="Synthetic host test; not a real board",
                 reserved_pins=sorted(CONSOLE_PINS[target]), assignable_pins=list(range(1, 13)),
                 input_only_pins=[6, 8, 10],
                 interfaces=[
                     {"id": "sensor-bus", "kind": "i2c", "instance": 0,
                      "pins": {"sda": 1, "scl": 2}, "rate": 100000},
                     {"id": "display-bus", "kind": "spi", "instance": 1,
                      "pins": {"sclk": 3, "mosi": 4, "miso": 6}, "rate": 10000000},
                     {"id": "gps-uart", "kind": "uart", "instance": 1,
                      "pins": {"tx": 7, "rx": 8}, "rate": 115200}],
                 devices=[
                     {"id": "status-led", "kind": "gpio", "driver": "fixture-driver",
                      "pin": 9, "direction": "output", "initial": 0, "pull": "none", "active_low": False},
                     {"id": "user-button", "kind": "gpio", "driver": "fixture-driver",
                      "pin": 10, "direction": "input", "initial": None, "pull": "up", "active_low": True},
                     {"id": "sensor-one", "kind": "i2c", "driver": "fixture-driver",
                      "interface": "sensor-bus", "address": 66},
                     {"id": "display-one", "kind": "spi", "driver": "fixture-driver",
                      "interface": "display-bus", "cs": 11, "clock_hz": 4000000, "mode": 0,
                      "cs_active_high": False},
                     {"id": "gps-one", "kind": "uart", "driver": "fixture-driver", "interface": "gps-uart"}])
    return board


def sdmmc_fixture(target, slot=1, width=4):
    board = fixture(target)
    if target == "esp32p4" and slot == 0:
        pins = dict(clk=43, cmd=44, d0=39, d1=40, d2=41, d3=42)
        board.update(assignable_pins=list(range(39, 45)), input_only_pins=[])
    else:
        pins = dict(clk=1, cmd=2, d0=3, d1=4, d2=5, d3=7)
    if width == 1:
        pins.update(d1=None, d2=None, d3=None)
    board["interfaces"] = [dict(id="native-sd", kind="sdmmc", instance=slot,
                                 pins=pins, width=width, io_voltage_mv=3300, rate=20_000_000)]
    board["devices"] = [dict(id="sd-slot", kind="sdmmc", driver="storage-sdmmc", interface="native-sd")]
    return board


def select(board):
    validate_board(board)
    return resolve({board["id"]: board}, board["id"], "f4r0")


class BoardBindingsTests(unittest.TestCase):
    def test_sd_supply_is_opt_in_for_p4_slot_zero(self):
        board = sdmmc_fixture("esp32p4", slot=0)
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            generate(select(board), out / "fixed")
            self.assertNotIn("EG_SDMMC_LDO4", (out / "fixed/selection.cmake").read_text())
            board["interfaces"][0]["io_ldo"] = 4
            generate(select(board), out / "powered")
            self.assertIn("set(EG_SDMMC_LDO4 ON)", (out / "powered/selection.cmake").read_text())
        for target, slot, channel in (("esp32s3", 0, 4), ("esp32p4", 1, 4),
                                      ("esp32p4", 0, 3), ("esp32p4", 0, True)):
            b = sdmmc_fixture(target, slot)
            b["interfaces"][0]["io_ldo"] = channel
            with self.assertRaises(ProfileError):
                validate_board(b)

    def test_both_targets_and_deterministic_tables(self):
        for target in ("esp32s3", "esp32p4"):
            board = fixture(target)
            generated = generate_bindings(select(board))
            board["interfaces"].reverse()
            board["devices"].reverse()
            self.assertEqual(generated, generate_bindings(select(board)))
            self.assertIn("EG_BOARD_INTERFACE_COUNT 3", generated)
            self.assertIn("EG_BOARD_DEVICE_COUNT 5", generated)

    def test_conflicts_and_invalid_bindings(self):
        mutations = [
            lambda b: b["interfaces"][0]["pins"].update(sda=6),
            lambda b: b["interfaces"][0]["pins"].update(sda=2),
            lambda b: b["interfaces"][0]["pins"].update(sda=0),
            lambda b: b["interfaces"][0].update(instance=2),
            lambda b: b["interfaces"][1].update(instance=0),
            lambda b: b["interfaces"][2].update(instance=0),
            lambda b: b["interfaces"][2].update(instance=5),
            lambda b: b["interfaces"][2]["pins"].update(tx=None, rx=None),
            lambda b: b["interfaces"][1]["pins"].update(mosi=None, miso=None),
            lambda b: b["interfaces"][1].update(rate=0),
            lambda b: b["devices"][0].update(pin=10),
            lambda b: b["devices"][0].update(pin=2),
            lambda b: b["devices"][0].update(initial=None),
            lambda b: b["devices"][0].update(active_low=1),
            lambda b: b["devices"][1].update(initial=1),
            lambda b: b["devices"][2].update(address=0x78),
            lambda b: b["devices"][2].update(interface="display-bus"),
            lambda b: b["devices"][2].update(interface="missing"),
            lambda b: b["devices"][3].update(clock_hz=10000001),
            lambda b: b["devices"][3].update(mode=4),
            lambda b: b["devices"][4].update(id="gps-uart"),
            lambda b: b["devices"].append(dict(b["devices"][2], id="second-sensor")),
            lambda b: b["devices"].append(dict(b["devices"][4], id="second-gps")),
            lambda b: b["interfaces"].append(dict(b["interfaces"][0], id="second-bus")),
            lambda b: b.update(routing_verified=False, assignable_pins=[], input_only_pins=[]),
            lambda b: b.update(routing_reference=" "),
            lambda b: b["reserved_pins"].pop(),
            lambda b: b.update(extra=True),
        ]
        for target in ("esp32s3", "esp32p4"):
            for n, mutate in enumerate(mutations):
                with self.subTest(target=target, mutation=n):
                    board = fixture(target)
                    mutate(board)
                    with self.assertRaises(ProfileError):
                        select(board)
        board = fixture("esp32s3")
        board["interfaces"][2]["instance"] = 4
        with self.assertRaises(ProfileError):
            select(board)
        board = fixture("esp32p4")
        board["interfaces"][2]["instance"] = 4
        select(board)

    def test_sdspi_binding_policy(self):
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            board = fixture(target)
            board["devices"][3]["driver"] = "storage-sdspi"
            selected = select(board)
            modules["fixture-driver"] = dict(modules["diagnostic-loopback"], id="fixture-driver",
                                             binding_kinds=["gpio", "i2c", "spi", "uart"])
            self.assertNotIn("storage-sdspi", build_selection.resolve(modules, presets, selected)["selected"])
            self.assertEqual(build_selection.resolve(modules, presets, selected,
                             drivers=["storage-sdspi"])["selected"], ["storage", "storage-sdspi"])
            for mutate in (
                lambda b: b["devices"][3].update(mode=1),
                lambda b: b["devices"][3].update(cs_active_high=True),
                lambda b: b["devices"][3].update(clock_hz=399999),
                lambda b: b["interfaces"][1]["pins"].update(miso=None),
                lambda b: b["devices"].append(dict(b["devices"][3], driver="spi",
                                                   id="other-spi", cs=12)),
            ):
                invalid = copy.deepcopy(board)
                mutate(invalid)
                with self.assertRaises(ProfileError):
                    select(invalid)

    def test_sdmmc_binding_policy(self):
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        for target in ("esp32s3", "esp32p4"):
            for slot in (0, 1):
                for width in (1, 4):
                    board = sdmmc_fixture(target, slot, width)
                    selected = select(board)
                    generated = generate_bindings(selected)
                    self.assertIn(f"EG_BOARD_SDMMC_MASK UINT16_C(0x{1 << slot:x})", generated)
                    self.assertIn(".pins.sdmmc", generated)
                    self.assertEqual(build_selection.resolve(modules, presets, selected)["selected"], [])
                    self.assertEqual(build_selection.resolve(modules, presets, selected,
                                     drivers=["storage-sdmmc"])["selected"], ["storage", "storage-sdmmc"])
            for mutate in (
                lambda b: b["interfaces"][0].update(instance=2),
                lambda b: b["interfaces"][0].update(width=8),
                lambda b: b["interfaces"][0].update(io_voltage_mv=1800),
                lambda b: b["interfaces"][0].update(rate=399999),
                lambda b: b["interfaces"][0].update(rate=40000000),
                lambda b: b["interfaces"][0]["pins"].update(d3=None),
                lambda b: b["interfaces"][0]["pins"].update(d0=6),
                lambda b: b["interfaces"][0]["pins"].update(d1=2),
                lambda b: b["devices"][0].update(driver="storage-sdspi"),
                lambda b: b["devices"].append(dict(b["devices"][0], id="second-sd")),
                lambda b: b["interfaces"].append(dict(b["interfaces"][0],
                                                       id="second-native", instance=0)),
            ):
                board = sdmmc_fixture(target)
                mutate(board)
                with self.assertRaises(ProfileError):
                    select(board)
        board = sdmmc_fixture("esp32p4", slot=0)
        board["interfaces"][0]["pins"].update(clk=44, cmd=43)
        with self.assertRaisesRegex(ProfileError, "fixed IOMUX"):
            select(board)

    def test_driver_catalog_and_no_implicit_selection(self):
        modules = build_selection.load_modules()
        presets = build_selection.load_presets(modules)
        board = select(fixture("esp32s3"))
        with self.assertRaises(ValueError):
            build_selection.resolve(modules, presets, board)
        modules["fixture-driver"] = dict(modules["diagnostic-loopback"], id="fixture-driver",
                                         binding_kinds=["gpio", "i2c", "spi", "uart"])
        self.assertNotIn("fixture-driver", build_selection.resolve(modules, presets, board)["selected"])
        self.assertIn("fixture-driver", build_selection.resolve(
            modules, presets, board, mode="generic-configurable", drivers=["fixture-driver"])["selected"])
        modules["fixture-driver"]["targets"] = ["esp32p4"]
        with self.assertRaises(ValueError):
            build_selection.resolve(modules, presets, board)

    @unittest.skipUnless(shutil.which("cc"), "requires host C compiler")
    def test_compiled_binding_api(self):
        for target in ("esp32s3", "esp32p4"):
            legacy = load_registry()["generic-" + target]
            empty = dict(legacy, schema_version=2, identity={"manufacturer": "Test",
                         "model": "Empty", "revision": "1"}, routing_reference="",
                         input_only_pins=[], interfaces=[], devices=[])
            for board, bound in ((legacy, 0), (empty, 0), (fixture(target), 1), (sdmmc_fixture(target), 2), (sdmmc_fixture(target, 0, 1), 3)):
                with self.subTest(target=target, version=board["schema_version"], bound=bound):
                    with tempfile.TemporaryDirectory() as tmp:
                        out = Path(tmp)
                        generate(select(board), out)
                        (out / "sdkconfig.h").write_text(
                            "#pragma once\n#define CONFIG_IDF_TARGET_" + target.upper() +
                            " 1\n#define CONFIG_ESPTOOLPY_FLASHSIZE_4MB 1\n"
                            "#define CONFIG_ESPTOOLPY_FLASHMODE_DIO 1\n"
                            "#define CONFIG_ESP_CONSOLE_UART_DEFAULT 1\n")
                        (out / "esp_err.h").write_text(
                            "#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n"
                            "#define ESP_ERR_INVALID_STATE 1\n")
                        exe = out / "test"
                        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-pedantic", "-I", str(out), "-I", str(ROOT / "components/eg_board/include"),
                            "-I", str(ROOT / "components/eg_platform/include"),
                            f"-DTEST_BOUND={bound}", f'-DTEST_VERSION={board["schema_version"]}',
                            str(ROOT / "components/eg_board/eg_board.c"),
                            str(ROOT / "tests/board_bindings_test.c"), "-o", str(exe)], check=True)
                        subprocess.run([str(exe)], check=True)
