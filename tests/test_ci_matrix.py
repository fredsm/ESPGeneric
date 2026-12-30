"""CI policy tests: immutable migration, balanced smoke, complete groups, and safe impact selection."""
import hashlib
import json
from collections import Counter
import subprocess
import unittest
from unittest.mock import patch

from tools.board_profiles import ProfileError, ROOT
from tools.ci_matrix import BUDGETS, CATALOG, IDENTITY, choose, comparison, key, load_cases


class CISelectionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases, cls.modules = load_cases()

    def select(self, mode="fast", groups=(), paths=(), changed=(), missing=False):
        return choose(self.cases, self.modules, mode, groups, paths, changed, missing)

    def test_preserved_native_matrix(self):
        # The first 203 rows are the exact previous native matrix. Append
        # future cases alongside their independent budgets; intentional
        # historical identity changes require reviewing this migration fence.
        legacy = self.cases[:203]
        old = [{k:r[k] for k in IDENTITY} for r in legacy]
        digest = hashlib.sha256(json.dumps(old, sort_keys=True, separators=(",", ":")).encode()).hexdigest()
        self.assertEqual(digest, "197ed8affe560f12bf4e8f2c1319c33bbb4862cb3db2666b8c7f7a2d5fc373f1")
        self.assertEqual(Counter(r["target"] for r in legacy), {"esp32s3":103, "esp32p4":100})
        self.assertEqual(sum(not r["publish"] for r in legacy), 67)
        self.assertTrue(all(bool(r["fixture"]) != r["publish"] for r in self.cases))
        full, mode, _ = self.select("full")
        self.assertEqual(mode, "full")
        self.assertEqual(full, self.cases)
        stage9 = [{k:r[k] for k in IDENTITY} for r in self.cases[:227]]
        self.assertEqual(hashlib.sha256(json.dumps(stage9,sort_keys=True,separators=(",",":")).encode()).hexdigest(),
                         '69466cde4a7e804699cab31d2a9ca3edaec1ca2d195c9d62cefabe8c830b6506')

    def test_fast_and_groups_cover_every_case(self):
        fast, mode, _ = self.select()
        self.assertEqual(mode, "fast")
        names = {r["case"] for r in fast}
        self.assertTrue({"minimal","power-psram","stage6-headless-complete","stage6-ui-complete","stage8-network-panel"} <= names)
        self.assertEqual(Counter(r["target"] for r in fast), {"esp32s3":5, "esp32p4":5})
        covered = set()
        for group in {r["group"] for r in self.cases}:
            rows, mode, _ = self.select("targeted", [group])
            self.assertEqual(mode, "targeted")
            self.assertEqual(set(map(key, rows)), {key(r) for r in self.cases if r["fast"] or r["group"] == group})
            self.assertEqual({r["target"] for r in rows}, {"esp32s3","esp32p4"})
            covered.update(map(key, rows))
        self.assertEqual(covered, set(map(key, self.cases)))
        rows, _, _ = self.select("targeted", ["management","peripherals"])
        self.assertEqual(set(map(key, rows)), {key(r) for r in self.cases if r["fast"] or r["group"] in {"management","peripherals"}})

    def test_impact_selection(self):
        # A direct provider is represented both alone and in coexistence,
        # automatically using cases which already include transitive dependencies.
        rows, mode, _ = self.select(paths=["components/eg_management_tools/eg_management_tools.c"])
        self.assertEqual(mode, "fast")
        for target in ("esp32s3","esp32p4"):
            names = {r["case"] for r in rows if r["target"] == target}
            self.assertTrue({"management-tools","stage8-network-panel"} <= names)
        self.assertLess(len(rows), 20)
        rows, mode, _ = self.select(paths=["components/eg_automation/eg_automation.c"])
        self.assertEqual(mode,"fast")
        self.assertTrue({"esp32s3/automation-dispatch-ui","esp32p4/automation-dispatch-ui"} <= set(map(key,rows)))
        rows, mode, _ = self.select(paths=["components/eg_ethernet_common/eg_ethernet_common.c"])
        self.assertEqual(mode, "fast")
        self.assertTrue(any("ethernet-native" in r["expect"] for r in rows if r["target"]=="esp32p4"))
        self.assertTrue(any("ethernet-spi" in r["expect"] for r in rows if r["target"]=="esp32s3"))
        fixture = "tests/fixtures/lcd-esp32s3.json"
        rows, _, _ = self.select(paths=[fixture])
        self.assertTrue({key(r) for r in self.cases if r["fixture"] == fixture} <= set(map(key, rows)))
        board = "boards/generic/esp32s3/board.json"
        rows, mode, _ = self.select(paths=[board])
        self.assertEqual(mode, "fast")
        self.assertTrue({key(r) for r in self.cases if r["target"] == "esp32s3" and
                         r["board"] in ("", "generic-esp32s3")} <= set(map(key, rows)))
        new = "esp32s3/management"
        self.assertIn(new, set(map(key, self.select(changed=[new])[0])))
        rows, _, _ = self.select(paths=["main/app_main.c","components/eg_config/eg_config.c","docs/stage-8.md"])
        self.assertEqual(rows, self.select()[0])
        for paths in (["CMakeLists.txt"], ["sdkconfig.defaults"], ["tools/build.py"], ["components/unknown/file.c"]):
            self.assertEqual(self.select(paths=paths)[:2], (self.cases, "full"))
        self.assertEqual(self.select(missing=True)[:2], (self.cases, "full"))

    def test_unified_firmware_impact(self):
        rows,mode,_=self.select(paths=["components/eg_firmware_common/eg_firmware.c"])
        self.assertEqual(mode,"fast")
        expected={key(r) for r in self.cases if r["fast"] or r["group"]=="ota"}
        self.assertEqual(set(map(key,rows)),expected)

    def test_single_recovery_selects_network_recovery_on_both_targets(self):
        for path in ("recovery/main/recovery_main.c", "tools/single_recovery.py",
                     "partitions.ota-single-net.csv", "features/ota-single/manifest.json"):
            with self.subTest(path=path):
                rows, mode, _ = self.select(paths=[path])
                self.assertEqual(mode, "fast")
                self.assertTrue({t+"/"+c for t in ("esp32s3", "esp32p4")
                                 for c in ("ota-single", "firmware-update-sd", "firmware-recovery-https")} <= set(map(key,rows)))
                self.assertLess(len(rows), 20)

    def test_invalid_selection_and_comparison(self):
        for mode, groups in (("targeted", []), ("fast", ["storage"]), ("full", ["tools"]), ("targeted", ["not-a-group"])):
            with self.assertRaises(ProfileError):
                self.select(mode, groups)
        self.assertEqual(comparison("0"*40, "a"*40, self.cases), ([], [], True))
        with patch("tools.ci_matrix.subprocess.run", side_effect=subprocess.CalledProcessError(1, "git")):
            self.assertEqual(comparison("b"*40, "a"*40, self.cases), ([], [], True))
        changed = dict(self.cases[0], group="foundation")
        prior = json.dumps({"cases":[changed,*self.cases[1:]]}).encode()
        with patch("tools.ci_matrix.subprocess.run", side_effect=[
                subprocess.CompletedProcess([],0,(CATALOG+"\0components/eg_storage/eg_storage.c\0").encode()),
                subprocess.CompletedProcess([],0,prior)]) as run:
            paths, rows, missing = comparison("b"*40, "a"*40, self.cases)
            self.assertFalse(missing)
            self.assertEqual(rows, [key(self.cases[0])])
            self.assertIn("--no-renames", run.call_args_list[0].args[0])
            self.assertIn(CATALOG, paths)
        # Limit-only changes must compile the affected case even when no
        # source or catalog row changed.
        prior = json.loads((ROOT/BUDGETS).read_text(encoding="utf-8"))
        ident = "esp32s3/management"
        prior["cases"][ident]["limit"]["bin"] -= 1
        with patch("tools.ci_matrix.subprocess.run", side_effect=[
                subprocess.CompletedProcess([],0,(BUDGETS+"\0").encode()),
                subprocess.CompletedProcess([],0,json.dumps(prior).encode())]):
            _, rows, missing = comparison("b"*40, "a"*40, self.cases)
            self.assertFalse(missing)
            self.assertEqual(rows, [ident])

    def test_dispatch_sleep_policy_exact_impact(self):
        selector="tools/build_selection.py"
        new=(ROOT/selector).read_text(encoding="utf-8")
        insertion='    if "automation-dispatch" in selected:\n        allowed |= {"automation", "automation-persistence", "automation-dispatch"}\n'
        self.assertIn(insertion,new)
        old=new.replace(insertion,"")
        for content,expected in ((old,"fast"),(old+"# unrelated structural change\n","full")):
            with patch("tools.ci_matrix.subprocess.run",side_effect=[
                    subprocess.CompletedProcess([],0,(selector+"\0").encode()),
                    subprocess.CompletedProcess([],0,content.encode())]):
                paths,rows,missing=comparison("b"*40,"a"*40,self.cases)
                self.assertEqual(self.select(paths=paths,changed=rows,missing=missing)[1],expected)

    def test_stage9_closure_exact_impact(self):
        edits = {
            "tools/verify_stage0.py": ('"stage8_final_reference", "stage9_final_reference")', '"stage8_final_reference")'),
            "tools/verify_composition.py": ('((panel_console or {"automation-dispatch", "serial-console"} <= expected) and symbol', '(panel_console and symbol'),
        }
        for path, (after, before) in edits.items():
            new = (ROOT/path).read_text(encoding="utf-8")
            self.assertIn(after, new)
            old = new.replace(after, before)
            for content, expected in ((old,"fast"),(old+"# unrelated structural change\n","full")):
                with patch("tools.ci_matrix.subprocess.run", side_effect=[
                        subprocess.CompletedProcess([],0,(path+"\0").encode()),
                        subprocess.CompletedProcess([],0,content.encode())]):
                    paths,rows,missing = comparison("b"*40,"a"*40,self.cases)
                    chosen, mode, _ = self.select(paths=paths,changed=rows,missing=missing)
                    self.assertEqual(mode, expected)
                    if path.endswith("verify_composition.py"):
                        self.assertTrue({t+"/automation-management-serial" for t in ("esp32s3","esp32p4")} <= set(map(key,chosen)))
        prior = json.loads((ROOT/BUDGETS).read_text(encoding="utf-8"))
        prior.pop("stage9_final_reference")
        with patch("tools.ci_matrix.subprocess.run", side_effect=[
                subprocess.CompletedProcess([],0,(BUDGETS+"\0").encode()),
                subprocess.CompletedProcess([],0,json.dumps(prior).encode())]):
            paths,rows,missing = comparison("b"*40,"a"*40,self.cases)
            self.assertEqual(len(rows),22)
            self.assertEqual(self.select(paths=paths,changed=rows,missing=missing)[1],"fast")

    def test_ota_foundation_exact_impact(self):
        from tools.ci_matrix import OTA_FOUNDATION_TRANSITIONS
        path="CMakeLists.txt"
        current=(ROOT/path).read_text(encoding="utf-8")
        self.assertEqual(len(OTA_FOUNDATION_TRANSITIONS[path][1]),64)
        old="test prior file\n"
        pair=(hashlib.sha256(old.encode()).hexdigest(),hashlib.sha256(current.encode()).hexdigest())
        for source,expected in ((old,"fast"),(old+"unrelated edit\n","full")):
            with patch.dict(OTA_FOUNDATION_TRANSITIONS,{path:pair}), patch("tools.ci_matrix.subprocess.run",side_effect=[
                    subprocess.CompletedProcess([],0,(path+"\0features/ota/manifest.json\0").encode()),
                    subprocess.CompletedProcess([],0,source.encode())]):
                paths,rows,missing=comparison("b"*40,"a"*40,self.cases)
                chosen,mode,_=self.select(paths=paths,changed=rows,missing=missing)
                self.assertEqual(mode,expected)
                self.assertTrue({t+"/"+c for t in ("esp32s3","esp32p4")
                                 for c in ("ota","ota-storage-flash")} <= set(map(key,chosen)))
        self.assertEqual(self.select(paths=[path])[1],"full")

    def test_configuration_frontend_exact_impact(self):
        from tools import ci_matrix
        path = "tools/build.py"
        catalog = "profiles/firmware-configurations.json"
        old = b"reviewed prior frontend\n"
        new = (ROOT / path).read_text(encoding="utf-8").encode()
        self.assertTrue(all(len(digest) == 64 for digest in ci_matrix.CONFIGURATION_FRONTEND_TRANSITION))
        pair = (hashlib.sha256(old).hexdigest(), hashlib.sha256(new).hexdigest())
        for source, expected in ((old, "fast"), (old + b"unrelated edit\n", "full")):
            with patch.object(ci_matrix, "CONFIGURATION_FRONTEND_TRANSITION", pair), patch(
                    "tools.ci_matrix.subprocess.run", side_effect=[
                        subprocess.CompletedProcess([], 0, (path + "\0" + catalog + "\0").encode()),
                        subprocess.CompletedProcess([], 0, source)]):
                paths, rows, missing = comparison("b"*40, "a"*40, self.cases)
                chosen, mode, _ = self.select(paths=paths, changed=rows, missing=missing)
                self.assertEqual(mode, expected)
                if expected == "fast":
                    self.assertEqual(chosen, self.select()[0])
        self.assertEqual(self.select(paths=[path])[1], "full")
        self.assertEqual(self.select(paths=[catalog, "schemas/build-profile-v1.schema.json",
                                            "schemas/firmware-configurations-v1.schema.json"])[0], self.select()[0])

    def test_ota_staging_exact_impact(self):
        path="tools/verify_composition.py"
        new=(ROOT/path).read_text(encoding="utf-8")
        start=new.index('            require({"esp_ota_begin"')
        end=new.index('        panel_console',start)
        prior=('            require(not ({"esp_ota_begin", "esp_ota_write", "esp_ota_end", "esp_ota_set_boot_partition"} & symbols),\n'
               '                    "OTA foundation must not link update operations")\n'
               '            require({"esp_ota_get_running_partition", "esp_ota_get_boot_partition"} <= symbols,\n'
               '                    "missing native OTA discovery")\n')
        old=new[:start]+prior+new[end:]
        for content,expected in ((old,"fast"),(old+"# unrelated structural change\n","full")):
            with patch("tools.ci_matrix.subprocess.run",side_effect=[
                    subprocess.CompletedProcess([],0,(path+"\0").encode()),
                    subprocess.CompletedProcess([],0,content.encode())]):
                paths,rows,missing=comparison("b"*40,"a"*40,self.cases)
                chosen,mode,_=self.select(paths=paths,changed=rows,missing=missing)
                self.assertEqual(mode,expected)
                self.assertTrue({t+"/"+c for t in ("esp32s3","esp32p4")
                                 for c in ("ota","ota-storage-flash")} <= set(map(key,chosen)))

    def test_shared_native_gates_and_artifact_controls(self):
        workflow = (ROOT/".github/workflows/firmware-ci.yml").read_text(encoding="utf-8")
        script = (ROOT/"tools/ci_build.sh").read_text(encoding="utf-8")
        for check in ("--validate --save-profile", "verify_composition", "verify_stage0",
                      "CONFIG_PM_ENABLE", "CONFIG_ESP_HOSTED", "CONFIG_SPIRAM", "CONFIG_ESP_WIFI_NVS_ENABLED",
                      "CONFIG_FATFS_VOLUME_COUNT", "artifacts.json"):
            self.assertIn(check, script)
        native = (ROOT/".github/workflows/native-build.yml").read_text(encoding="utf-8")
        self.assertIn("fromJSON(inputs.matrix)", native)
        self.assertIn("needs.profiles.outputs.overflow_count != '0'", workflow)
        self.assertIn("if: matrix.publish", native)
        self.assertIn("matrix.fast && inputs.mode != 'full'", native)
        self.assertIn("cancel-in-progress: ${{ github.event_name != 'workflow_dispatch' }}", workflow)
        self.assertIn("python3 -m unittest discover -s tests -v", workflow)


if __name__ == "__main__":
    unittest.main()
