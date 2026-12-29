import hashlib
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from tools.board_profiles import ROOT, ProfileError, load_registry
from tools.build_selection import load_modules, load_presets, resolve
from tools.board_profiles import resolve as resolve_board
from tools.ota_manifest import prefix
from tools.ota_profile import compatibility_id, SINGLE_SLOT_BYTES
from tools.verify_composition import verify_partitions
from tools.single_recovery import generate


class SingleRecoveryTests(unittest.TestCase):
    def test_policy(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "policy.exe"
            subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror",
                            "-I",str(ROOT/"recovery/main"),
                            str(ROOT/"recovery/main/recovery_policy.c"),
                            str(ROOT/"tests/single_recovery_policy_test.c"),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)

    def test_boot_selection(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe=Path(tmp)/"boot.exe"
            comp=ROOT/"components/eg_ota_single"
            subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror",
                            *["-I"+str(x) for x in (ROOT/"tests/ota_stubs",ROOT/"tests/stubs",
                               ROOT/"recovery/main",comp/"include")],
                            str(comp/"eg_ota_single.c"),str(ROOT/"tests/single_recovery_boot_test.c"),
                            "-o",str(exe)],check=True)
            subprocess.run([str(exe)],check=True)

    def test_composition_and_signed_identity(self):
        reg = load_registry()
        mods = load_modules()
        presets = load_presets(mods)
        for target, chip in (("esp32s3",9),("esp32p4",18)):
            board = resolve_board(reg,"generic-"+target,"f4r0",target)
            single = resolve(mods,presets,board,features=["ota-single"])
            ab = resolve(mods,presets,board,features=["ota"])
            self.assertNotEqual(compatibility_id(single),compatibility_id(ab))
            with self.assertRaises(ProfileError):
                resolve(mods,presets,board,features=["ota-single","ota"])
            with self.assertRaises(ProfileError):
                resolve(mods,presets,board,features=["ota-single"],drivers=["storage-flash"])
            image=bytearray(SINGLE_SLOT_BYTES)
            image[0],image[1],image[23]=0xe9,1,1
            struct.pack_into("<H",image,12,chip)
            struct.pack_into("<I",image,32,0xabcd5432)
            image[48:54]=b"1.2.3\0"
            self.assertEqual(prefix(single,image)[5],2)
            with self.assertRaises(ProfileError):prefix(ab,image)
            with self.assertRaises(ProfileError):prefix(single,image+bytes(16))

    def test_layout_and_recovery_identity(self):
        rows=[(1,2,0x9000,0x6000,"nvs"),(1,1,0xf000,0x1000,"phy_init"),
              (0,0,0x10000,0x80000,"recovery"),(0,0x10,0x90000,0x300000,"ota_0"),
              (1,2,0x390000,0x3000,"eg_config"),(1,0,0x393000,0x2000,"otadata")]
        def table(rows):
            raw=b"".join(struct.pack("<HBBII16sI",0x50aa,t,s,o,n,l.encode(),0) for t,s,o,n,l in rows)
            raw+=b"\xeb\xeb"+b"\xff"*14+hashlib.md5(raw).digest()
            return raw.ljust(0xc00,b"\xff")
        verify_partitions(table(rows),False,4,single=True)
        with self.assertRaises(ProfileError):verify_partitions(table(rows),False,4,ota=True)
        with self.assertRaises(ProfileError):verify_partitions(table(rows[:-1]),False,4,single=True)
        with tempfile.TemporaryDirectory() as tmp:
            ident={"target":"esp32s3","flash":4,"compatibility":"ab"*32,"minimum":(1,2,3),"key":""}
            a=generate(Path(tmp),ident)
            self.assertEqual(a,generate(Path(tmp),ident))
            self.assertNotEqual(a,generate(Path(tmp),dict(ident,minimum=(1,2,4))))
