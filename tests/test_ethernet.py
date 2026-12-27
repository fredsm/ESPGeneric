"""Ethernet selection and exclusive routing policy; no physical testing."""
import copy
import unittest
from tools.board_profiles import load_registry, resolve, validate_board, ProfileError
from tools.board_bindings import generate_bindings
from tools.build_selection import load_modules, load_presets, resolve as select
from test_board_bindings import fixture

class EthernetTests(unittest.TestCase):
    def test_selection(self):
        modules=load_modules()
        presets=load_presets(modules)
        boards=load_registry()
        for target in ("esp32s3","esp32p4"):
            b=resolve(boards,target=target)
            self.assertEqual(set(select(modules,presets,b,drivers=["ethernet-spi"])["selected"]),
                             {"connectivity","network","ethernet-spi"})
            if target=="esp32s3":
                with self.assertRaises(ProfileError):
                    select(modules,presets,b,drivers=["ethernet-native"])
            else:
                with self.assertRaises(ProfileError):
                    select(modules,presets,b,drivers=["ethernet-native","ethernet-spi"])
            self.assertIn("EG_BOARD_HAS_ETHERNET 0",generate_bindings(b))
        p=resolve(boards,"esp32-p4-function-ev-board-v1-5-2")
        self.assertIn("EG_BOARD_ETH_IP101",generate_bindings(p))
        self.assertEqual(p["ethernet"]["pins"]["clock"],50)
        with self.assertRaises(ProfileError):
            select(modules,presets,p,drivers=["ethernet-spi"])

    def test_spi_binding(self):
        for target in ("esp32s3","esp32p4"):
            b=fixture(target)
            b["interfaces"]=[]
            b["devices"]=[]
            b["ethernet"]={"kind":"w5500-spi","instance":1,"rate":10000000,
                            "pins":{"sclk":1,"mosi":2,"miso":6,"cs":3,"irq":8,"reset":None}}
            validate_board(b)
            self.assertIn("EG_BOARD_ETH_W5500",generate_bindings(b))
            for field,value in (("irq",1),("cs",6),("sclk",0)):
                bad=copy.deepcopy(b)
                bad["ethernet"]["pins"][field]=value
                with self.assertRaises(ProfileError):validate_board(bad)
            bad=copy.deepcopy(b)
            bad["interfaces"]=[{"id":"other","kind":"spi","instance":1,
                                "rate":1000000,"pins":{"sclk":4,"mosi":5,"miso":10}}]
            with self.assertRaises(ProfileError):validate_board(bad)

    def test_runtime(self):
        import os, shutil, subprocess, tempfile
        from pathlib import Path
        root=Path(__file__).resolve().parents[1]
        cc=shutil.which(os.environ.get("CC","cc"))
        self.assertIsNotNone(cc)
        names=["eg_ethernet_common","eg_network","eg_connectivity","eg_resources","eg_capabilities","eg_events","eg_board","eg_platform"]
        includes=["-I"+str(root/"tests"/n) for n in ("ethernet_stubs","wifi_stubs","network_stubs","stubs")]
        includes += ["-I"+str(root/"components"/n/"include") for n in names]
        sources=[root/"tests/ethernet_runtime_test.c",root/"components/eg_ethernet_common/eg_ethernet.c"]
        sources += [root/"components"/n/(n+".c") for n in ("eg_connectivity","eg_resources","eg_capabilities","eg_events")]
        with tempfile.TemporaryDirectory() as tmp:
            for spi in (0,1):
                binary=Path(tmp)/("ethernet_"+str(spi)+(".exe" if os.name=="nt" else ""))
                subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror",f"-DEG_ETH_SPI={spi}",*includes,*map(str,sources),"-o",str(binary)],check=True)
                for args in ([],["unbound"],["install"],["stop"]):
                    subprocess.run([str(binary),*args],check=True)
