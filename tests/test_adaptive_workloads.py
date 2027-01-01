"""Offline partition planning, owner tests and cross-target scheduling stress."""
import copy
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

from tools.board_profiles import ProfileError, ROOT, load_registry
from tools.build import load_configurations, resolve_request
from tools.build_selection import generate, load_modules, load_presets
from tools.flash_layout import MIB, ALIGN, entries, plan, verify_image
from tools.ota_profile import compatibility_id, slot_bytes
from tools.verify_composition import verify_partitions


class AdaptiveWorkloads(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.boards = load_registry()
        cls.modules = load_modules()
        cls.presets = load_presets(cls.modules)
        cls.catalog = load_configurations(cls.boards, cls.modules, cls.presets)
        cls.demo = cls.catalog["devkitc-s3-adaptive-demo"]
        cls.flash = cls.demo["resources"]["flash"]

    def resolve(self, request):
        return resolve_request(self.boards, self.modules, self.presets, request)[1]

    def test_capacity_and_partition_map(self):
        for mb in (4, 8, 16, 32):
            for ab in (False, True):
                for fat in (False, True):
                    selected = (["ota"] if ab else []) + (["storage-flash"] if fat else [])
                    layout = plan(mb, selected, self.flash)
                    end = 0
                    data = bytearray()
                    for name, (typ, sub, offset, size, flags) in entries(layout).items():
                        self.assertGreaterEqual(offset, end)
                        self.assertEqual(offset % (4096 if typ else ALIGN), 0)
                        self.assertGreater(size, 0)
                        end = offset + size
                        data.extend(struct.pack("<HBBII16sI", 0x50AA, typ, sub, offset, size,
                                                name.encode(), flags))
                    self.assertEqual(end, layout["end"])
                    self.assertLessEqual(end, mb * MIB)
                    data.extend(b"\xeb\xeb" + b"\xff"*14 + hashlib.md5(data).digest())
                    data.extend(b"\xff" * (0xc00 - len(data)))
                    verify_partitions(data, fat, mb, ab, layout=layout)
                    with self.assertRaises(ProfileError):
                        verify_partitions(data, fat, mb, ab, layout=dict(layout, slot=layout["slot"]+ALIGN))
                    if fat:
                        self.assertGreaterEqual(layout["data_bytes"], MIB)
                    if ab:
                        self.assertLessEqual(layout["slot"], 3*MIB)
        with self.assertRaises(ProfileError):
            plan(4, ["ota", "storage-flash"], dict(self.flash, application_bytes=2*MIB))
        with self.assertRaises(ProfileError):
            plan(16, [], dict(self.flash, preferred_percent=True))

    def test_recovery_layout(self):
        self.assertEqual(plan(4, ["ota-single"], self.flash)["recovery"], MIB//2)
        net = ["ota-single", "firmware-recovery-https"]
        self.assertEqual(plan(8, net, self.flash)["recovery"], 2*MIB)
        for mb, modules, cfg in ((4, net, self.flash), (8, net, dict(self.flash, max_slot_bytes=2*MIB)),
                                 (16, ["ota-single", "storage-flash"], self.flash)):
            with self.assertRaises(ProfileError):
                plan(mb, modules, cfg)

    def test_identity_and_real_image_margin(self):
        for key in ("devkitc-s3-adaptive-demo", "guition-p4-adaptive-demo"):
            profile = copy.deepcopy(self.catalog[key])
            first = self.resolve(profile)
            size = slot_bytes(first) - self.flash["growth_bytes"]
            verify_image(first, size)
            with self.assertRaises(ProfileError):
                verify_image(first, size+1)
            profile["resources"]["cpu"]["max_batch"] = 1
            other = self.resolve(profile)
            self.assertEqual(compatibility_id(first), compatibility_id(other))
            self.assertNotEqual(first["fingerprint"], other["fingerprint"])
            profile["resources"]["flash"]["preferred_percent"] = 10
            self.assertNotEqual(compatibility_id(first), compatibility_id(self.resolve(profile)))
            del profile["resources"]["flash"]
            self.assertNotEqual(compatibility_id(first), compatibility_id(self.resolve(profile)))

    def test_cross_capacity_release_profiles(self):
        from tools.verify_phase13 import capacity_profiles

        profiles = list(capacity_profiles(self.boards, self.modules, self.presets, self.catalog))
        self.assertEqual({b["id"] for b, _ in profiles}, set(self.boards))
        for target, required in (("esp32s3", {0, 2, 8}), ("esp32p4", {0, 16, 32})):
            capacities = {b["memory"]["psram_mb"] for b, _ in profiles if b["target"] == target}
            self.assertTrue(required <= capacities)
        for board, selection in profiles:
            with self.subTest(board=board["id"], variant=board["memory"]["id"]):
                self.assertTrue({"ota", "storage-flash"} <= set(selection["selected"]))
                verify_image(selection, self.flash["application_bytes"])
                self.assertLessEqual(selection["layout"]["end"], board["memory"]["flash_mb"] * MIB)

    def test_invalid_workloads(self):
        for pool, name, field, value in (("queue","events","max_count",9),
                ("queue","tools","max_count",3), ("handles","files","max_count",5),
                ("storage","transfer","min_bytes",0), ("storage","cache","max_bytes",4097),
                ("cpu",None,"slice_us",0), ("cpu",None,"max_batch",True)):
            profile = copy.deepcopy(self.demo)
            rule = profile["resources"][pool]
            (rule[name] if name else rule)[field] = value
            with self.assertRaises(ProfileError):
                self.resolve(profile)

    def test_runtime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc and not os.environ.get("CI"):
            self.skipTest("Host C compiler unavailable")
        self.assertTrue(cc)
        dirs = ["eg_tools", "eg_events", "eg_resources", "eg_platform", "eg_capabilities",
                "eg_storage", "eg_storage_fat"]
        sources = ["eg_events/eg_events", "eg_events/eg_pressure", "eg_resources/eg_resource_contract",
                   "eg_resources/eg_resource_budget", "eg_resources/eg_resources", "eg_tools/eg_tools",
                   "eg_capabilities/eg_capabilities", "eg_storage/eg_fs", "eg_storage/eg_storage",
                   "eg_storage/eg_persist", "eg_storage_fat/eg_storage_fat"]
        for name in ("devkitc-s3-adaptive-demo", "guition-p4-adaptive-demo"):
            with self.subTest(profile=name), tempfile.TemporaryDirectory() as tmp:
                board, selected = resolve_request(self.boards, self.modules, self.presets, self.catalog[name])
                self.run_workload(cc, dirs, sources, Path(tmp), board["target"], selected)

    def run_workload(self, cc, dirs, sources, out, target, selected):
        generate(selected, out)
        binary = out / ("adaptive.exe" if os.name == "nt" else "adaptive")
        subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                f"-DCONFIG_IDF_TARGET_{target.upper()}=1", "-include", str(out/"eg_adaptive_generated.h"),
                "-Itests/adaptive", "-Itests/stubs", "-Imain",
                *["-Icomponents/" + d + "/include" for d in dirs],
                *["components/" + s + ".c" for s in sources],
                "tests/adaptive/workloads.c","-o",str(binary)],cwd=ROOT,check=True)
        subprocess.run([str(binary)],check=True,timeout=15)
