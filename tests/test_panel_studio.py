"""Offline tests for the optional Panel, with no listener or hardware."""
import base64
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from simulator.panel import Denied, PAGE, patch, path
from tools.board_profiles import ROOT
from tools.build_selection import load_modules


class StudioTests(unittest.TestCase):
    def test_assets(self):
        html = PAGE.read_text(encoding="utf-8")
        self.assertEqual(html.count("<script>"), 1)
        js = html.split("<script>")[1].split("</script>")[0]
        digest = base64.b64encode(hashlib.sha256(js.encode()).digest()).decode()
        self.assertIn("sha256-"+digest, (PAGE.parent/"studio_csp.h").read_text())
        self.assertNotRegex(js, r"localStorage|sessionStorage|document\.cookie|eval\(|https?://")
        self.assertLess(len(html.encode()), 49152)
        self.assertIn('data-platform="device"', html)
        self.assertNotIn("panel-studio", (ROOT/"features/web-panel/manifest.json").read_text())
        self.assertIn("panel-studio", load_modules())

    def test_frames(self):
        frame = dict(width=2, height=3, frame="0123"*6)
        rect, original = patch(None,frame)
        self.assertEqual(rect[:4], [0,0,2,3])
        self.assertEqual(patch(original,frame)[0][-1],"")
        frame["frame"]="0123"*2+"ffff"*2+"0123"*2
        rect, _ = patch(original,frame)
        self.assertEqual(rect[:4], [0,1,2,1])
        self.assertEqual(base64.b64decode(rect[4]), b"\xff"*4)

    def test_destinations(self):
        self.assertEqual(path("SD/Tracks/Hill.gpx"),"SD/Tracks/Hill.gpx")
        for invalid in ["../a","SD/a//b","SD/%2f","SD/foo.","SD/vault.egb","Internal/.egprivate.tmp",
                        "Internal/a\\b","SD/Wallet.egb","SD/CATIMA.csv","User/Notes"]:
            with self.assertRaises(Denied):
                path(invalid)

    def test_clock_and_pairing(self):
        src=ROOT/"components/eg_panel_studio"
        with tempfile.TemporaryDirectory() as temp:
            exe=Path(temp)/"test.exe"
            subprocess.run([os.getenv("CXX","c++"),"-std=c++17","-Wall","-Werror","-I",src/"include",
                            src/"access.cpp",ROOT/"tests/panel_access_test.cpp","-o",exe],check=True)
            subprocess.run([exe],check=True,timeout=15)
