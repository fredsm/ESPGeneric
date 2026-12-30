import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from tools.board_profiles import ROOT, ProfileError, load_registry, resolve as resolve_board
from tools.build_selection import load_modules, load_presets, resolve
from tools.ci_matrix import load_cases, choose, key

class FirmwareUpdateTests(unittest.TestCase):
    def test_compositions(self):
        cases, modules = load_cases()
        rows, mode, _ = choose(cases, modules, "fast", paths=["features/firmware-update/manifest.json"])
        self.assertEqual(mode, "fast")
        self.assertGreaterEqual(len(cases), 259)
        workflow=(ROOT/".github/workflows/native-build.yml").read_text(encoding="utf-8")
        self.assertIn("!contains(format(',{0},', matrix.expect), ',ota-single,')",workflow)
        defaults=(ROOT/"sdkconfig.firmware-update.defaults").read_text()
        self.assertIn("CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192",defaults)
        new = [r for r in rows if "firmware-update" in r["expect"].split(",")]
        self.assertEqual(len(new), 8)
        self.assertEqual({r["target"] for r in new}, {"esp32s3","esp32p4"})
        boards=load_registry(); presets=load_presets(modules)
        for target in ("esp32s3","esp32p4"):
            board=resolve_board(boards,"generic-"+target,"f4r0",target)
            with self.assertRaises(ProfileError):
                resolve(modules,presets,board,features=["firmware-update"])
            for strategy in (["ota-single"],["ota-https","ota-activation"]):
                self.assertIn("firmware-update",resolve(modules,presets,board,features=strategy+["firmware-update"])["selected"])

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","gcc"))
        self.assertIsNotNone(cc)
        comp=ROOT/"components"
        includes=[ROOT/"tests"/d for d in ("ota_https_stubs","ota_stubs","network_stubs","stubs")]
        includes += [comp/c/"include" for c in ("eg_console","eg_firmware_sd","eg_ota_single","eg_firmware_recovery_https","eg_storage","eg_firmware_update","eg_firmware_common","eg_ota_https","eg_ota","eg_config","eg_network","eg_connectivity","eg_events","eg_lifecycle","eg_capabilities","eg_platform")]
        includes += [ROOT/"recovery/main",comp/"eg_ota"]
        for target in ("ESP32S3","ESP32P4"):
            for single,sd,network in ((False,False,False),(True,False,False),(True,True,False),(True,False,True)):
                with self.subTest(target=target,single=single,sd=sd), tempfile.TemporaryDirectory() as tmp:
                    temp=Path(tmp);exe=temp/"update.exe"
                    (temp/"firmware_ca.h").write_text("static const unsigned char release_ca[]={67,65,0};\n")
                    (temp/"eg_features_generated.h").write_text('#define EG_OTA_COMPATIBILITY_ID "'+'ab'*32+'"\n'+("#define EG_BUILD_HAS_OTA_SINGLE 1\n" if single else "")+("#define EG_BUILD_HAS_FIRMWARE_SD 1\n" if sd else "")+("#define EG_BUILD_HAS_FIRMWARE_RECOVERY_HTTPS 1\n" if network else ""))
                    sources=[comp/"eg_firmware_update"/f for f in ("eg_firmware_update.c","eg_firmware_url.c")]
                    sources += [comp/"eg_console/eg_console.c"]
                    sources += [comp/"eg_config"/f for f in ("eg_config.c","eg_config_firmware_url.c")]
                    if single:sources += [ROOT/"recovery/main/recovery_policy.c"]
                    if network:sources += [comp/"eg_config/eg_config_recovery_net.c",comp/"eg_firmware_recovery_https/recovery_request.c"]
                    subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target+"=1","-DEG_CONSOLE_FIRMWARE_UPDATE=1","-I"+str(temp),*["-I"+str(x) for x in includes],*[str(p) for p in sources],str(ROOT/"tests/firmware_update_test.c"),"-o",str(exe)],check=True)
                    subprocess.run([str(exe)],check=True)

    def test_trial_guard(self):
        cc=shutil.which(os.environ.get("CC","gcc"))
        self.assertIsNotNone(cc)
        comp=ROOT/"components"
        includes=[ROOT/"tests"/d for d in ("ota_https_stubs","ota_stubs","network_stubs","stubs")]
        includes += [comp/c/"include" for c in ("eg_firmware_update","eg_firmware_common","eg_config","eg_network","eg_connectivity","eg_events","eg_lifecycle","eg_capabilities","eg_platform")]
        for target in ("ESP32S3","ESP32P4"):
            with self.subTest(target=target), tempfile.TemporaryDirectory() as tmp:
                exe=Path(tmp)/"trial.exe"
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DCONFIG_IDF_TARGET_"+target+"=1",*["-I"+str(x) for x in includes],str(comp/"eg_firmware_update/eg_firmware_trial.c"),str(ROOT/"tests/firmware_trial_test.c"),"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
