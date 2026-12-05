#!/usr/bin/env python3
"""Fast, fully portable guard tests for the HMI-authoritative pipeline."""
from pathlib import Path
import tempfile
import runpy
import sys
import unittest
from unittest import mock

import hmi_reference as hmi


class AuthorityTests(unittest.TestCase):
    def test_missing_page_choices(self):
        for answers, expected in ((["c", "home"], ("home", False)),
                                  (["n"], ("newPage", True))):
            with mock.patch("builtins.input", side_effect=answers):
                self.assertEqual(hmi.select_page(["home"], "newPage"), expected)
        with mock.patch("builtins.input", side_effect=["a"]):
            with self.assertRaisesRegex(ValueError, "annulée"):
                hmi.select_page(["home"], "missing")
        with mock.patch("builtins.input", side_effect=AssertionError("unexpected question")):
            self.assertEqual(hmi.select_page(["home"], "home"), ("home", False))

    def test_missing_hmi_creation_plan(self):
        with tempfile.TemporaryDirectory() as folder:
            with mock.patch.object(hmi, "EDIT_ROOT", Path(folder)), \
                 mock.patch("builtins.input", side_effect=["8.0.0"]):
                hmi.prepare_creation(hmi.SMALL, "new.HMI", "home")
                self.assertTrue((Path(folder) / "new/new.HMI/origin.json").is_file())
                self.assertFalse(any(Path(folder).rglob("*.tft")))

    def test_platformio_no_publish_uses_existing_cli(self):
        targets = {}
        project = Path(__file__).resolve().parents[2]

        class FakeEnv:
            def subst(self, value):
                return str(project)

            def AddCustomTarget(self, **kwargs):
                targets[kwargs["name"]] = kwargs["actions"]

        runpy.run_path(str(Path(__file__).with_name("pio_nextion_targets.py")),
                       init_globals={"Import": lambda _: None, "env": FakeEnv()})
        with mock.patch("subprocess.run", return_value=mock.Mock(returncode=0)) as run:
            self.assertEqual(targets["no-publish"](None, None, None), 0)
            run.assert_called_once_with(
                [sys.executable, str(project / "nextion/scripts/hmi_reference.py"),
                 "compile", "--no-publish"], cwd=str(project), check=False)
        with mock.patch("subprocess.run", return_value=mock.Mock(returncode=7)):
            self.assertEqual(targets["no-publish"](None, None, None), 7)

    def test_local_validation_never_publishes(self):
        for unchanged in (True, False):
            with self.subTest(unchanged=unchanged), \
                 mock.patch.object(hmi.tracking, "classify", return_value="clean"), \
                 mock.patch.object(hmi, "_unchanged", return_value=unchanged), \
                 mock.patch.object(hmi.legacy, "nxwright_path"), \
                 mock.patch.object(hmi, "_candidate"), \
                 mock.patch.object(hmi, "_commit_success"), \
                 mock.patch.object(hmi.shutil, "copytree"), \
                 mock.patch.object(hmi.shutil, "rmtree"), \
                 mock.patch.object(hmi, "_publish_github") as publish:
                hmi.compile_from_hmi(publish=False)
                publish.assert_not_called()

    def test_checkout_newlines_and_macos_unicode_paths_preserve_hmi_receipt(self):
        # Exercise both HMI families, with actual Git-for-Windows CRLF
        # conversion and the macOS-style path used by our CI publisher tests.
        for model in hmi.MODEL_SET:
            with self.subTest(model=model), tempfile.TemporaryDirectory() as folder:
                root = (Path(folder) / "Users" / "developer" / "Library"
                        / "Application Support" / "Études Nextion" / "Flow.io-Waveshare")
                source = hmi.tracking.source_path(root, model)
                pages = source / "pages"
                pages.mkdir(parents=True)
                app = source / "app.toml"
                script = pages / "pageHome.nx"
                app.write_bytes(b'name = "Flowio"\nencoding = "iso-8859-15"\n')
                script.write_bytes(b'on page.load:\n  t0.txt="Ready"\n')
                binary_font = source / "fonts" / "font.zi"
                binary_font.parent.mkdir()
                binary_font.write_bytes(b"native\r\nfont\x00")
                renderers = root / "nextion" / "scripts"
                renderers.mkdir(parents=True)
                generators = (hmi.tracking.SMALL_GENERATORS
                              if model == hmi.SMALL else
                              hmi.tracking.LARGE_GENERATORS)
                for name in generators:
                    (renderers / name).write_bytes(b"# renderer\nvalue = 1\n")
                assets = root / "nextion" / "assets"
                assets.mkdir(parents=True)
                image = assets / "pump.png"
                image.write_bytes(b"image\r\nbytes\x00")
                official_hmi = hmi.tracking.hmi_path(root, model)
                official_hmi.parent.mkdir(parents=True)
                official_hmi.write_bytes(b"official, immutable HMI binary")
                original = hmi.tracking.fingerprint(root, model)
                hmi.tracking.write(root, model)
                self.assertEqual(hmi.tracking.classify(root, model), "clean")

                for path in (app, script, renderers / generators[0]):
                    path.write_bytes(path.read_bytes().replace(b"\n", b"\r\n"))
                self.assertEqual(hmi.tracking.fingerprint(root, model), original)
                self.assertEqual(hmi.tracking.classify(root, model), "clean")

                # A genuine edit is still detected (not masked by newline
                # canonicalization), and binary resources must be exact.
                script.write_bytes(script.read_bytes() + b'  t0.txt="Changed"\r\n')
                self.assertEqual(hmi.tracking.classify(root, model), "source")
                script.write_bytes(b'on page.load:\r\n  t0.txt="Ready"\r\n')
                self.assertEqual(hmi.tracking.classify(root, model), "clean")
                image.write_bytes(image.read_bytes() + b"\x01")
                self.assertEqual(hmi.tracking.classify(root, model), "source")

    def test_refuse_source_only_edits(self):
        for state in ("source", "both"):
            with self.subTest(state=state):
                with self.assertRaisesRegex(RuntimeError, "HMI is the sole authority"):
                    hmi._guard_sources({hmi.SMALL: state})

    def test_allow_hmi_only_edits(self):
        hmi._guard_sources({hmi.SMALL: "hmi", hmi.BIG: "clean"})

    def test_noop_depends_on_valid_manifest(self):
        with mock.patch.object(hmi.legacy, "_binary_manifest_current", return_value=True):
            self.assertTrue(hmi._unchanged({hmi.SMALL: "clean", hmi.BIG: "clean"}, False))
            self.assertFalse(hmi._unchanged({hmi.SMALL: "hmi", hmi.BIG: "clean"}, False))
            self.assertFalse(hmi._unchanged({hmi.SMALL: "clean", hmi.BIG: "clean"}, True))
        with mock.patch.object(hmi.legacy, "_binary_manifest_current", return_value=False):
            self.assertFalse(hmi._unchanged({hmi.SMALL: "clean", hmi.BIG: "clean"}, False))

    def test_release_names_are_model_specific(self):
        self.assertNotEqual(hmi._asset_name(hmi.BIG, "tft"),
                            hmi._asset_name("NX8048P070_011", "tft"))
        self.assertEqual(len(hmi.ALL_TFT), 3)
        self.assertEqual(len(hmi.MODEL_SET), 2)

    def test_rollback_restores_both_files_and_trees(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "source"
            source.mkdir()
            (source / "program.nx").write_text("stable")
            hmi_file = root / "original.HMI"
            hmi_file.write_bytes(b"trusted native file")
            to_create = root / "later.bin"
            backup = hmi._snapshot([source, hmi_file, to_create], root / "backup")
            (source / "program.nx").write_text("changed")
            (source / "extra.nx").write_text("new")
            hmi_file.write_bytes(b"replaced")
            to_create.write_bytes(b"new")
            hmi._restore(backup)
            self.assertEqual((source / "program.nx").read_text(), "stable")
            self.assertFalse((source / "extra.nx").exists())
            self.assertEqual(hmi_file.read_bytes(), b"trusted native file")
            self.assertFalse(to_create.exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
