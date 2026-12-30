"""Stage 10A-C read-only discovery, layout, identity, and provisioning gates."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, ProfileError, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, generate
from tools.ota_profile import compatibility_id, OTA_INITIAL_ARTIFACT, OTA_SLOT_BYTES, artifact_paths
from tools.build import REQUIRED_ARTIFACTS
from tools.verify_composition import verify_partitions
from tools.verify_stage0 import verify_flash_args


def table(path):
    types={"app":0,"data":1}
    subs={"nvs":2,"phy":1,"ota_0":0x10,"ota_1":0x11,"ota":0,"fat":0x81}
    entries=[]
    for line in (ROOT/path).read_text().splitlines():
        if not line or line.startswith("#"): continue
        name,typ,sub,off,size,flags=map(str.strip,line.split(","))
        n=int(size[:-1])*1048576 if size.endswith("M") else int(size,0)
        entries.append(struct.pack("<HBBII16sI",0x50aa,types[typ],subs[sub],int(off,0),n,name.encode(),int(flags or "0",0)))
    return checksum(b"".join(entries))


def checksum(raw):
    return (raw+b"\xeb\xeb"+b"\xff"*14+hashlib.md5(raw).digest()).ljust(0xc00,b"\xff")


class OtaTests(unittest.TestCase):
    def test_layout_and_provisioning(self):
        for fat in (False,True):
            path="partitions.ota-storage-flash.csv" if fat else "partitions.ota.csv"
            data=table(path)
            for flash in (4,8,16,32): verify_partitions(data,fat,flash,True)
            for selected,capacity,ota in ((not fat,4,True),(fat,2,True),(fat,4,False)):
                with self.assertRaises(ProfileError):verify_partitions(data,selected,capacity,ota)
            # Mutate OTA offset, recompute checksum: semantic validation rejects it.
            end=data.index(b"\xeb\xeb"+b"\xff"*14)
            raw=data[:end];n=raw.index(b"ota_1")-12
            changed=raw[:n+4]+struct.pack("<I",0x230000)+raw[n+8:]
            with self.assertRaises(ProfileError):verify_partitions(checksum(changed),fat,4,True)
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            with tempfile.TemporaryDirectory() as tmp:
                root=Path(tmp)
                initial=root/OTA_INITIAL_ARTIFACT;initial.write_bytes(b"\xff"*8192)
                args={"flash_files":{"0" if target=="esp32s3" else "0x2000":"bootloader/bootloader.bin","0x8000":"partition_table/partition-table.bin","0x10000":"espgeneric.bin","0x213000":OTA_INITIAL_ARTIFACT},"flash_settings":{"flash_mode":"dio","flash_size":"4MB"},"extra_esptool_args":{"chip":target}}
                (root/"flasher_args.json").write_text(json.dumps(args))
                verify_flash_args(root,board,True)
                with self.assertRaises(ProfileError):verify_flash_args(root,board)
                initial.write_bytes(b"\x00"*8192)
                with self.assertRaises(ProfileError):verify_flash_args(root,board,True)

    def test_composition_identity_and_budget(self):
        modules=load_modules();presets=load_presets(modules)
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        identities=set()
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                empty=select(modules,presets,board,mode)
                self.assertEqual(empty["selected"],[])
                self.assertEqual(artifact_paths(REQUIRED_ARTIFACTS,empty),REQUIRED_ARTIFACTS)
                plain=select(modules,presets,board,mode,features=["ota"])
                fat=select(modules,presets,board,mode,features=["ota"],drivers=["storage-flash"])
                self.assertEqual(plain["selected"],["ota"])
                self.assertEqual(set(fat["selected"]),{"ota","storage","storage-flash"})
                for chosen in (plain,fat):
                    digest=compatibility_id(chosen)
                    self.assertEqual(len(digest),64)
                    self.assertEqual(compatibility_id(dict(chosen,selected=list(reversed(chosen["selected"])))),digest)
                    self.assertEqual(compatibility_id(dict(chosen,fingerprint="different")),digest)
                    self.assertNotEqual(compatibility_id(dict(chosen,board_fingerprint="different")),digest)
                    self.assertEqual(artifact_paths(REQUIRED_ARTIFACTS,chosen),REQUIRED_ARTIFACTS+(OTA_INITIAL_ARTIFACT,))
                    with tempfile.TemporaryDirectory() as tmp:
                        generate(chosen,Path(tmp));self.assertIn(digest,(Path(tmp)/"eg_features_generated.h").read_text())
                    identities.add(digest)
            for case,base in (("ota","minimal"),("ota-storage-flash","storage-flash")):
                entry=budgets["cases"][target+"/"+case]
                self.assertEqual(entry["baseline"],budgets["stage10_foundation_reference"]["measurements"][target+"/"+base])
                prior=budgets["stage10_auth_reference"]["previous_limits"][target+"/"+case]
                for m,v in entry["baseline"].items():self.assertEqual(prior[m]-v,1024 if m=="diram" else 16384)
        self.assertEqual(len(identities),4)
        auth=budgets["stage10_auth_reference"]
        self.assertEqual(auth["run"],52598382684)
        self.assertEqual(auth["growth"],{"bin":65536,"image":65536,"diram":2048})
        for key,actual in auth["measurements"].items():
            self.assertEqual(budgets["cases"][key]["limit"],{m:v+auth["growth"][m] for m,v in actual.items()})
        reference=budgets["stage10_stream_reference"]
        self.assertEqual(reference["run"],52596285578)
        keys={t+"/"+c for t in ("esp32s3","esp32p4") for c in ("ota","ota-storage-flash")}
        self.assertEqual(set(reference["measurements"]),keys)
        for key,actual in reference["measurements"].items():
            for metric,value in actual.items():
                self.assertLessEqual(value,budgets["cases"][key]["limit"][metric])

    def test_closure_fence(self):
        from tools.verify_stage0 import evaluate_budget
        from tools.ci_matrix import load_cases,key,choose
        from tools.build_selection import power_sleep_supported
        budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text())
        ref=budgets["stage10_final_reference"]
        cases,mods=load_cases()
        ota_cases={key(r):r for r in cases if r["group"]=="ota" and "ota" in r["expect"].split(",") and "firmware-update" not in r["expect"].split(",")}
        fresh={t+"/ota-complete" for t in ("esp32s3","esp32p4")}
        self.assertEqual(set(ref["measurements"]),set(ota_cases)-fresh)
        self.assertEqual(len(ref["measurements"]),22)
        self.assertEqual(ref["run"],52625831438)
        self.assertEqual(ref["growth"],{"bin":4096,"image":4096,"diram":512})
        for name,actual in ref["measurements"].items():
            row=ota_cases[name];entry=budgets["cases"][name]
            board={"id":row["board"] or "generic-"+row["target"],"target":row["target"],
                   "memory":{"id":row["variant"]}}
            sel={"mode":row["mode"],"selected":entry["selected"]}
            report=evaluate_budget(budgets,board,sel,row["case"],actual)
            self.assertTrue(report["passed"],name)
            for metric,value in actual.items():
                prior=ref["previous_limits"][name][metric]
                if value>prior:
                    self.assertTrue(name.endswith("/ota-console") and metric=="diram")
                    self.assertEqual(entry["limit"][metric],value+512)
                else:self.assertEqual(entry["limit"][metric],prior)
                bad=dict(actual);bad[metric]=min(entry["limit"][metric],value+ref["growth"][metric])+1
                self.assertFalse(evaluate_budget(budgets,board,sel,row["case"],bad)["passed"])
        for name in fresh:
            row=ota_cases[name];selected=row["expect"].split(",")
            self.assertTrue(power_sleep_supported(selected))
            self.assertTrue({"ota-management","ota-activation","ota-https","ota-local","storage-flash","power"}<=set(selected))
            self.assertFalse({"display","touch","serial-console"} & set(selected))
            self.assertLess(budgets["cases"][name]["limit"]["bin"],OTA_SLOT_BYTES)
        rows,mode,_=choose(cases,mods,"fast",paths=["components/eg_ota/eg_ota.c"])
        self.assertEqual(mode,"fast")
        self.assertEqual(len(rows),10+sum(r["group"]=="ota" for r in cases))
        self.assertTrue(set(ota_cases)<=set(map(key,rows)))

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        modules=load_modules();presets=load_presets(modules)
        comp=ROOT/"components"
        for target in ("esp32s3","esp32p4"):
            for fat in (False,True):
                with self.subTest(target=target,fat=fat),tempfile.TemporaryDirectory() as tmp:
                    out=Path(tmp);board=resolve(load_registry(),target=target)
                    chosen=select(modules,presets,board,"generic-configurable",features=["ota"],drivers=["storage-flash"] if fat else [])
                    generate(chosen,out)
                    exe=out/("ota.exe" if os.name=="nt" else "ota")
                    includes=[out,ROOT/"tests/ota_stubs",ROOT/"tests/stubs"]+[comp/c/"include" for c in ("eg_ota","eg_board","eg_capabilities","eg_platform")]
                    subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",'-DTARGET_NAME="'+target+'"','-DCONFIG_IDF_TARGET_'+target.upper()+'=1',*["-I"+str(x) for x in includes],str(ROOT/"tests/ota_runtime_test.c"),str(comp/"eg_ota/eg_ota.c"),str(comp/"eg_ota/eg_ota_manifest.c"),str(comp/"eg_capabilities/eg_capabilities.c"),"-o",str(exe),"-lcrypto"],check=True)
                    subprocess.run([str(exe)],check=True)

    def test_activation(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        modules=load_modules();presets=load_presets(modules);comp=ROOT/"components"
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp);board=resolve(load_registry(),target=target)
                chosen=select(modules,presets,board,"board-specific",features=["ota-activation"])
                generate(chosen,out)
                exe=out/("ota.exe" if os.name=="nt" else "ota")
                includes=[out,ROOT/"tests/ota_stubs",ROOT/"tests/stubs"]+[comp/c/"include" for c in
                    ("eg_ota","eg_ota_activation","eg_board","eg_capabilities","eg_platform","eg_firmware_common","eg_lifecycle","eg_events")]
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic",
                    '-DTARGET_NAME="'+target+'"','-DCONFIG_IDF_TARGET_'+target.upper()+'=1',
                    *["-I"+str(x) for x in includes],str(ROOT/"tests/ota_runtime_test.c"),
                    str(comp/"eg_ota/eg_ota.c"),str(comp/"eg_ota/eg_ota_manifest.c"),
                    str(comp/"eg_ota_activation/eg_ota_activation.c"),
                    str(comp/"eg_ota_activation/eg_firmware_ab.c"),str(comp/"eg_firmware_common/eg_firmware.c"),
                    str(comp/"eg_capabilities/eg_capabilities.c"),"-o",str(exe),"-lcrypto"],check=True)
                subprocess.run([str(exe)],check=True)
