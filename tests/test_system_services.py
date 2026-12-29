"""Optional system services and one-shot time sources on both targets."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tools.board_profiles import ROOT, load_registry, resolve
from tools.build_selection import load_modules, load_presets, resolve as select, power_sleep_supported

class SystemServicesTests(unittest.TestCase):
    def test_compositions(self):
        modules=load_modules();presets=load_presets(modules)
        for target in ("esp32s3","esp32p4"):
            board=resolve(load_registry(),target=target)
            for mode in ("board-specific","generic-configurable"):
                self.assertEqual(select(modules,presets,board,mode)["selected"],[])
                for feature in ("system-info","system-diagnostics","system-time"):
                    self.assertEqual(select(modules,presets,board,mode,features=[feature])["selected"],sorted(["management",feature]))
                self.assertEqual(sorted(select(modules,presets,board,mode,features=["time-sntp"])["selected"]),
                    ["connectivity","management","network","system-time","time-sntp"])
            budgets=json.loads((ROOT/"profiles/stage-0-budgets.json").read_text(encoding="utf-8"))
            ref=budgets["stage8_services_reference"]
            for case,base,flash,ram in (("system-services","management",8192,512),
                ("system-services-coexist","management-services",8192,512),
                ("system-time-sources","rtc-gnss",16384,1024),("system-time-network","network",32768,2048)):
                entry=budgets["cases"][target+"/"+case]
                self.assertEqual(entry["baseline"],ref["measurements"][target+"/"+base])
                for key,val in entry["baseline"].items():
                    self.assertEqual(entry["limit"][key]-val,ram if key=="diram" else flash)
                base_features=["system-info","system-diagnostics","system-time"]
                drivers=[]
                fixture=None
                if case=="system-services-coexist":
                    base_features+=["power","connectivity","storage","tool-runtime","peripheral-manager"]
                    fixture="peripheral-services"
                if case=="system-time-network":base_features+=["time-sntp"]
                if case=="system-time-sources":
                    fixture="rtc-gnss"
                    drivers=["gnss-nmea","gpio-mcp23017","rtc-ds3231","sensor-bh1750","sensor-bme280","sensor-ds18b20","sensor-ina219","sensor-lis3dh","sensor-mpu6050","sensor-sht31"]
                selected_board=board
                if fixture:
                    raw=json.loads((ROOT/"tests/fixtures"/f"{fixture}-{target}.json").read_text())
                    selected_board=resolve({raw["id"]:raw},raw["id"],"f4r0")
                self.assertEqual(sorted(select(modules,presets,selected_board,"generic-configurable",features=base_features,drivers=drivers)["selected"]),entry["selected"])
            self.assertTrue(power_sleep_supported(["power","management","system-info","system-time","system-diagnostics"]))
            self.assertFalse(power_sleep_supported(["power","management","system-time","network","connectivity","time-sntp"]))

    def test_runtime(self):
        cc=shutil.which(os.environ.get("CC","cc"));self.assertIsNotNone(cc)
        components=["eg_system_info","eg_system_diagnostics","eg_time","eg_time_sntp","eg_management","eg_system","eg_board",
            "eg_platform","eg_memory","eg_lifecycle","eg_resources","eg_events","eg_config","eg_ds3231","eg_gnss",
            "eg_peripherals","eg_i2c","eg_uart","eg_driver","eg_capabilities","eg_network","eg_connectivity"]
        sources=["eg_system_info/eg_system_info.c","eg_system_diagnostics/eg_system_diagnostics.c","eg_time/eg_time.c",
            "eg_time/eg_time_sources.c","eg_time_sntp/eg_time_sntp.c","eg_time_sntp/eg_sntp_socket.c"]
        for target in ("esp32s3","esp32p4"):
            with self.subTest(target=target),tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp)
                (out/"eg_features_generated.h").write_text("#define EG_BUILD_HAS_GNSS_NMEA 1\n#define EG_BUILD_HAS_RTC_DS3231 1\n")
                includes=["-I"+str(out)]+["-I"+str(ROOT/"tests"/p) for p in ("time_stubs","network_stubs","stubs")]+[
                    "-I"+str(ROOT/"components"/c/"include") for c in components]
                exe=out/("services.exe" if os.name=="nt" else "services")
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-pedantic","-DESP_ERR_TIMEOUT=0x107",
                    "-DCONFIG_IDF_TARGET_"+target.upper()+"=1",*includes,str(ROOT/"tests/system_services_test.c"),
                    *[str(ROOT/"components"/s) for s in sources],"-o",str(exe)],check=True)
                subprocess.run([str(exe)],check=True)
