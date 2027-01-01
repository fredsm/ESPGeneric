"""Compile the real adapters with generated workload settings for both targets."""
import copy
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.board_profiles import ROOT, ProfileError, load_registry
from tools.build import load_configurations, resolve_request
from tools.build_selection import generate, load_modules, load_presets


class WorkloadServices(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.boards = load_registry()
        cls.modules = load_modules()
        cls.presets = load_presets(cls.modules)
        cls.catalog = load_configurations(cls.boards, cls.modules, cls.presets)

    def resolve(self, config):
        return resolve_request(self.boards, self.modules, self.presets, config)[1]

    def test_invalid_settings(self):
        for pool, name, key, n in (("buffers", "render", "min_bytes", 2),
                                   ("buffers", "ota", "min_bytes", 257),
                                   ("handles", "sessions", "max_count", 2),
                                   ("queue", "input", "min_count", 0),
                                   ("queue", "refresh", "max_count", 17),
                                   ("queue", "automation", "max_count", 9)):
            config = copy.deepcopy(self.catalog["devkitc-s3-workload-demo"])
            config["resources"][pool][name][key] = n
            with self.assertRaises(ProfileError):
                self.resolve(config)
        for bad in ("tool-0", "tool-01", "tool-65536", "tool-x"):
            config = copy.deepcopy(self.catalog["guition-p4-workload-demo"])
            members = config["resources"]["queue"]["tools"]["members"]
            members[bad] = members.pop("tool-1")
            with self.assertRaises(ProfileError):
                self.resolve(config)

    def test_pressure_and_power(self):
        from tools.resource_config import PRESSURE
        root = ROOT / "components"
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        for name, mhz in (("devkitc-s3-workload-demo", 240), ("guition-p4-workload-demo", 400)):
            config = copy.deepcopy(self.catalog[name])
            pools = config["resources"]
            for invalid in ({"free_percent": 20}, {"largest_percent": 36},
                            {"recovery_ms": 0}, {"free_percent": True}, {"extra": 1}):
                pools["pressure"] = dict(PRESSURE, **invalid)
                with self.assertRaises(ProfileError):
                    self.resolve(config)
            pools["pressure"] = dict(free_percent=15, recover_free_percent=25,
                                     largest_percent=30, recover_largest_percent=40, recovery_ms=100)
            pools["internal"] = {"reserve_bytes": 500, "scratch":
                                 dict(min_bytes=0, preferred_percent=1, max_bytes=1024)}
            sel = self.resolve(config)
            with self.subTest(profile=name), tempfile.TemporaryDirectory() as tmp:
                out = Path(tmp)
                generate(sel, out)
                exe = out / ("pm.exe" if os.name == "nt" else "pm")
                deps = "platform board system power events resources capabilities ui_render ui tools display render"
                includes = [ROOT / "tests/stubs"] + [root / ("eg_" + d) / "include" for d in deps.split()]
                sources = [root / path for path in ("eg_events/eg_events.c", "eg_events/eg_pressure.c",
                           "eg_resources/eg_resource_budget.c", "eg_resources/eg_resource_contract.c",
                           "eg_power/eg_power.c", "eg_capabilities/eg_capabilities.c")]
                subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                "-DCONFIG_PM_ENABLE=1", f"-DCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ={mhz}",
                                "-DCONFIG_IDF_TARGET_" + sel["target"].upper() + "=1",
                                "-include", str(out / "eg_adaptive_generated.h"),
                                *["-I" + str(p) for p in includes], *map(str, sources),
                                "tests/adaptive/recovery.c", "tests/power_pm_stub.c",
                                "-o", str(exe)], check=True, cwd=ROOT)
                subprocess.run([str(exe)], check=True, timeout=15)

    def test_service_paths(self):
        cases = {
            "keyboard_render_test": "keyboard ui_render render ui_input ui tools display input gestures touch capabilities events resources",
            "ui_render_test": "ui_render render ui tools display capabilities events resources",
            "ui_input_test": "ui_input ui tools display input gestures touch capabilities events resources",
            "network_runtime_test": "network connectivity capabilities events",
            "ota_local_runtime_test": "storage ota_stream ota_local capabilities events",
            "ota_https_runtime_test": "ota_https",
            "adaptive/lanes": "automation automation_dispatch tools capabilities events",
        }
        root = ROOT / "components"
        tests = ROOT / "tests"
        cc = shutil.which(os.environ.get("CC", "cc"))
        self.assertIsNotNone(cc)
        for profile in ("devkitc-s3-workload-demo", "guition-p4-workload-demo"):
            config = copy.deepcopy(self.catalog[profile])
            selection = self.resolve(config)
            with tempfile.TemporaryDirectory() as tmp:
                generate(selection, Path(tmp))
                for name, modules in cases.items():
                    with self.subTest(profile=profile, name=name):
                        out = Path(tmp)
                        if name == "adaptive/lanes":
                            # Exercise fractional admission on the two-slot binding.
                            config["resources"]["queue"]["tools"]["members"]["tool-3"]["preferred_percent"] = 50
                            out = out / "lanes"
                            generate(self.resolve(config), out)
                        args = [cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                                "-DCONFIG_IDF_TARGET_" + selection["target"].upper() + "=1",
                                "-include", str(out / "eg_adaptive_generated.h")]
                        if name.startswith("ota"):
                            args.append("-DEG_FIRMWARE_SD_TRANSPORT=1")
                        include = [tests / d for d in ("ota_https_stubs", "ota_stubs", "network_stubs", "stubs")]
                        deps = "platform resources capabilities events tools input display ui network connectivity ota firmware_common"
                        include += [root / ("eg_" + d) / "include"
                                    for d in sorted(set((deps + " " + modules).split()))]
                        src = [tests / (name + ".c"), tests / "adaptive/pressure.c", root / "eg_events/eg_pressure.c",
                               root / "eg_resources/eg_resource_budget.c",
                               root / "eg_resources/eg_resource_contract.c", out / "eg_budget_generated.c"]
                        src += [root / ("eg_" + m) / ("eg_" + m + ".c") for m in modules.split()]
                        if name == "keyboard_render_test":
                            args += ["-DEG_UI_INPUT_MODAL=1", "-DEG_RENDER_KEYBOARD=1"]
                            src += [root / "eg_keyboard" / ("eg_keyboard_" + suffix + ".c")
                                    for suffix in ("layout", "modal", "render")]
                        if name == "ota_local_runtime_test":
                            src.append(root / "eg_storage/eg_fs.c")
                        exe = out / ("test.exe" if os.name == "nt" else "test")
                        subprocess.run([*args, *["-I" + str(d) for d in include], *map(str, src),
                                        "-o", str(exe)], check=True)
                        subprocess.run([str(exe)], check=True, timeout=30)
