import contextlib
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from tools.board_profiles import ProfileError, load_registry, resolve as resolve_board
from tools.build_selection import load_modules, load_presets
from tools.build import (
    REQUIRED_ARTIFACTS, build_relative, check_existing_identity, interactive_request,
    interactive_selection, load_configurations, write_resolved_profile,
    invalidate_report, main, native_arguments, report_artifacts, request_for,
    resolve_request, safe_build_path, save_profile, validate_profile,
)


class BuildUtilityTests(unittest.TestCase):
    def setUp(self):
        self.boards = load_registry()
        self.modules = load_modules()
        self.presets = load_presets(self.modules)
        self.board = resolve_board(self.boards, target="esp32s3")
        self.request = request_for(self.board, "board-specific", "minimal", [], [], [])
        _, self.selection = resolve_request(self.boards, self.modules, self.presets, self.request)

    def test_deterministic_build_directory(self):
        first = build_relative(self.board, self.selection)
        _, second = resolve_request(self.boards, self.modules, self.presets, self.request)
        self.assertEqual(first, build_relative(self.board, second))
        modified = dict(self.request, drivers=["diagnostic-loopback"])
        _, different = resolve_request(self.boards, self.modules, self.presets, modified)
        self.assertNotEqual(first, build_relative(self.board, different))
        self.assertEqual(different["selected"], ["diagnostics", "diagnostic-loopback"])
        modified = dict(self.request, mode="generic-configurable")
        _, mode = resolve_request(self.boards, self.modules, self.presets, modified)
        self.assertNotEqual(first, build_relative(self.board, mode))

    def test_profile_roundtrip_and_no_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "profiles" / "selected.json"
            save_profile(path, self.request)
            self.assertEqual(validate_profile(json.loads(path.read_text())), self.request)
            with self.assertRaises(FileExistsError):
                save_profile(path, self.request)
            self.assertEqual(json.loads(path.read_text()), self.request)

    def test_invalid_profile(self):
        for changed in (dict(self.request, schema_version=True),
                        dict(self.request, drivers=["bad driver"]),
                        dict(self.request, unknown=True),
                        dict(self.request, id="invalid id"),
                        dict(self.request, id=None),
                        dict(self.request, mode="unknown")):
            with self.subTest(changed=changed), self.assertRaises(ProfileError):
                validate_profile(changed)
        with self.assertRaises(ProfileError):
            resolve_request(self.boards, self.modules, self.presets, dict(self.request, board="no-board"))

    def test_catalog_roundtrip_and_unchanged_identity(self):
        configurations = load_configurations(self.boards, self.modules, self.presets)
        self.assertTrue({"s3-minimal", "p4-minimal"} <= configurations.keys())
        self.assertEqual({resolve_request(self.boards, self.modules, self.presets, p)[0]["target"]
                          for p in configurations.values()}, {"esp32s3", "esp32p4"})
        with tempfile.TemporaryDirectory() as directory, patch("tools.build.native_idf") as native:
            root = Path(directory)
            for ident, selected in configurations.items():
                with self.subTest(ident=ident), contextlib.redirect_stdout(io.StringIO()) as output:
                    saved = root / (ident + ".json")
                    self.assertEqual(main(["--configuration", ident, "--validate", "--save-profile", str(saved)]), 0)
                    self.assertEqual(json.loads(saved.read_text()), selected)
                    self.assertEqual(main(["--profile", str(saved), "--validate"]), 0)
                    board, composition = resolve_request(self.boards, self.modules, self.presets, selected)
                    standalone = dict(selected)
                    del standalone["id"]
                    self.assertEqual(resolve_request(self.boards, self.modules, self.presets, standalone), (board, composition))
                    build = root / ident
                    build.mkdir()
                    write_resolved_profile(build, selected)
                    self.assertEqual(json.loads((build / "build-profile.json").read_text()), selected)
                    self.assertIn(build_relative(board, composition).as_posix(), output.getvalue())
            native.assert_not_called()

    def test_catalog_preserves_list_order_and_rejects_invalid_entries(self):
        named = dict(self.request, id="test", features=["system-info", "diagnostics"])
        with tempfile.TemporaryDirectory() as directory:
            catalog = Path(directory) / "configurations.json"
            for invalid in ({}, [], [self.request], [named, named], [dict(named, variant="no-variant")],
                            [dict(named, features=["no-feature"])], [dict(named, unknown=True)], [None]):
                with self.subTest(invalid=invalid):
                    catalog.write_text(json.dumps(invalid), encoding="utf-8")
                    with self.assertRaises(ProfileError):
                        load_configurations(self.boards, self.modules, self.presets, catalog)
            catalog.write_text(json.dumps([named]), encoding="utf-8")
            saved = Path(directory) / "selected.json"
            with patch("tools.build.CONFIGURATION_CATALOG", catalog), contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(main(["--configuration", "test", "--validate", "--save-profile", str(saved)]), 0)
                self.assertEqual(json.loads(saved.read_text()), named)
                copied = Path(directory) / "copied.json"
                self.assertEqual(main(["--profile", str(saved), "--validate", "--save-profile", str(copied)]), 0)
                self.assertEqual(json.loads(copied.read_text()), named)
                legacy = dict(named)
                del legacy["id"]
                legacy_path = Path(directory) / "legacy.json"
                legacy_path.write_text(json.dumps(legacy), encoding="utf-8")
                canonical = Path(directory) / "canonical.json"
                self.assertEqual(main(["--profile", str(legacy_path), "--validate", "--save-profile", str(canonical)]), 0)
                self.assertEqual(json.loads(canonical.read_text()), dict(legacy, features=sorted(legacy["features"])))

    def test_catalog_list_and_interactive_selection(self):
        with patch("tools.build.native_idf") as native, contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(main(["--list-configurations"]), 0)
            self.assertIn("s3-minimal: generic-esp32s3 / f4r0", output.getvalue())
            self.assertIn("p4-minimal: generic-esp32p4 / f4r0", output.getvalue())
            native.assert_not_called()
        catalog = load_configurations(self.boards, self.modules, self.presets)
        index = sorted(catalog).index("p4-diagnostics") + 1
        answers = iter(["2", str(index)])
        selected = interactive_selection(self.boards, self.modules, self.presets,
                                         ask=lambda _: next(answers), emit=lambda _: None)
        self.assertEqual(selected["id"], "p4-diagnostics")

    def test_interactive_selection(self):
        # Sorted boards: p4 first and s3 second; choose s3 and defaults.
        answers = iter(["invalid", "2", "", "", "", "", "diagnostic-loopback", ""])
        request = interactive_request(self.boards, self.modules, self.presets,
                                      ask=lambda _: next(answers), emit=lambda _: None)
        board, selection = resolve_request(self.boards, self.modules, self.presets, request)
        self.assertEqual(board["target"], "esp32s3")
        self.assertEqual(selection["selected"], ["diagnostics", "diagnostic-loopback"])

    def test_native_command_isolated_and_all_options(self):
        modified = dict(self.request, drivers=["diagnostic-loopback"], mode="generic-configurable")
        args = native_arguments(Path("/tmp/build directory"), self.board, modified, "configure")
        self.assertIn("-DESPGENERIC_DRIVERS=diagnostic-loopback", args)
        self.assertIn("-DESPGENERIC_MODE=generic-configurable", args)
        self.assertIn("-DESPGENERIC_EXCLUDE=", args)
        self.assertEqual(args[-1], "reconfigure")
        self.assertEqual(args[:2], ["-B", str(Path("/tmp/build directory"))])
        size = native_arguments(Path("/tmp/build directory"), self.board, modified, "size")
        self.assertEqual(size[-5:], ["size", "--format", "text", "--output-file",
                                    str(Path("/tmp/build directory/size-table.txt"))])
        self.assertEqual(native_arguments(Path("/tmp/build"), self.board, modified, "flash", "COM7")[-3:],
                         ["-p", "COM7", "flash"])

    def test_safe_build_path(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            self.assertEqual(safe_build_path(root, build_relative(self.board, self.selection)),
                             root.resolve() / build_relative(self.board, self.selection))
            with self.assertRaises(ProfileError):
                safe_build_path(root, Path("build/../outside"))

    def test_artifacts_and_hashes(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory).resolve()
            for relative in REQUIRED_ARTIFACTS:
                path = build / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                if relative == "generated/board/selection.json":
                    path.write_text(json.dumps(self.board), encoding="utf-8")
                elif relative == "generated/composition/selection.json":
                    path.write_text(json.dumps(self.selection), encoding="utf-8")
                elif relative != "build-profile.json":
                    path.write_bytes(b"example")
            report = report_artifacts(build, self.board, self.selection, self.request)
            self.assertEqual(len(report["artifacts"]), len(REQUIRED_ARTIFACTS))
            artifact = next(a for a in report["artifacts"] if a["path"] == "espgeneric.bin")
            self.assertEqual(artifact["sha256"], hashlib.sha256(b"example").hexdigest())
            self.assertEqual(json.loads((build / "artifacts.json").read_text()), report)
            self.assertEqual(json.loads((build / "build-profile.json").read_text()), self.request)
            invalidate_report(build)
            self.assertFalse((build / "artifacts.json").exists())
            (build / "espgeneric.bin").unlink()
            with self.assertRaises(ProfileError):
                report_artifacts(build, self.board, self.selection, self.request)

    def test_existing_identity_rejects_stale(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            (build / "sdkconfig").write_text("stale")
            with self.assertRaises(ProfileError):
                check_existing_identity(build, self.board, self.selection)
            (build / "sdkconfig").unlink()
            path = build / "generated/board/selection.json"
            path.parent.mkdir(parents=True)
            path.write_text(json.dumps(dict(self.board, fingerprint="wrong")))
            with self.assertRaises(ProfileError):
                check_existing_identity(build, self.board, self.selection)

    def test_identity_rejects_altered_or_malformed_stamp(self):
        with tempfile.TemporaryDirectory() as directory:
            build = Path(directory)
            path = build / "generated/board/selection.json"
            path.parent.mkdir(parents=True)
            path.write_text(json.dumps(dict(self.board, target="wrong")))
            with self.assertRaises(ProfileError):
                check_existing_identity(build, self.board, self.selection)
            path.write_text("[]")
            with self.assertRaises(ProfileError):
                check_existing_identity(build, self.board, self.selection)

    def test_cli_validate_without_idf(self):
        with patch("tools.build.native_idf") as native, contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(main(["--board", "generic-esp32p4", "--driver", "diagnostic-loopback", "--validate"]), 0)
            self.assertIn("diagnostics, diagnostic-loopback", output.getvalue())
            native.assert_not_called()

    def test_cli_print_build_dir(self):
        with patch("tools.build.native_idf") as native, contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(main(["--board", self.request["board"], "--print-build-dir"]), 0)
            self.assertEqual(output.getvalue().strip(), build_relative(self.board, self.selection).as_posix())
            native.assert_not_called()

    def test_cli_reject_unsafe_or_ambiguous_actions(self):
        with patch("tools.build.native_idf") as native, contextlib.redirect_stderr(io.StringIO()):
            for args in (["--board", "generic-esp32s3", "--flash"],
                         ["--board", "generic-esp32s3", "--monitor"],
                         ["--board", "generic-esp32s3", "--port", "COM7"],
                         ["--profile", "example.json", "--board", "generic-esp32s3"],
                         ["--configuration", "s3-minimal", "--board", "generic-esp32s3"],
                         ["--configuration", "s3-minimal", "--profile", "example.json"],
                         ["--configuration", "s3-minimal", "--interactive"],
                         ["--configuration", "s3-minimal", "--list-configurations"],
                         ["--configuration", "unknown", "--validate"],
                         ["--configuration", "", "--validate"],
                         ["--board", "generic-esp32s3", "--list-boards"]):
                self.assertEqual(main(args), 1)
            native.assert_not_called()


if __name__ == "__main__":
    unittest.main()
