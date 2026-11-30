#!/usr/bin/env python3
"""Exercise the Editor provenance guard against a real isolated Git history."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import run_nextion
import build_nextion_800x480 as dual

from check_editor_sync import MODELS, ensure


class EditorSyncTest(unittest.TestCase):
    def test_target_scope_and_blocking(self):
        with tempfile.TemporaryDirectory(prefix="nextion-sync-test-") as folder:
            root = Path(folder)

            def git(*args):
                subprocess.run(["git", "-C", str(root), *args], check=True,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)

            def commit(message):
                git("add", ".")
                git("-c", "user.name=Nextion test", "-c", "user.email=test@example.invalid",
                    "commit", "-m", message)

            git("init")
            hmis = {}
            for model in MODELS:
                source = root / f"nextion/tests/{model}/7.0.0/source/app.toml"
                source.parent.mkdir(parents=True)
                source.write_text('format = 1\n')
                hmi = root / f"nextion/releases/7.0.0/FlowIO_Nextion_{model}-7.0.0.HMI"
                hmi.parent.mkdir(parents=True, exist_ok=True)
                hmi.write_bytes(b"initial")
                hmis[model] = hmi
            commit("synchronized sources")
            ensure(root)

            # An unrelated 3.5-inch HMI must still block three-model exports,
            # but does not participate in a build of the single 5/7 source.
            hmis[MODELS[0]].write_bytes(b"Editor update")
            commit("small Editor update")
            with self.assertRaisesRegex(RuntimeError, "newer than"):
                ensure(root)
            ensure(root, (MODELS[1],))

            # Scoping is not a bypass: both dirty and newer shared HMIs fail.
            hmis[MODELS[1]].write_bytes(b"shared Editor update")
            with self.assertRaisesRegex(RuntimeError, "uncommitted changes"):
                ensure(root, (MODELS[1],))
            commit("shared Editor update")
            with self.assertRaisesRegex(RuntimeError, "newer than"):
                ensure(root, (MODELS[1],))
            with self.assertRaises(ValueError):
                ensure(root, ())


class ForceAllModelsTest(unittest.TestCase):
    def test_force_uses_isolated_sources_and_exports_fresh_tfts(self):
        with tempfile.TemporaryDirectory(prefix="nextion-force-test-") as folder:
            root = Path(folder)
            (root / ".pio").mkdir()
            source = root / "nextion/tests/NX8048P050_011/7.0.0/source"
            source.mkdir(parents=True)
            original = source / "app.toml"
            original.write_text("original", encoding="utf-8")
            output = root / ".pio/nextion-output"
            large = output / "800x480/7.0.0"
            nx = root / "nxwright"
            events = []

            def compile_small(*, refresh, force):
                self.assertFalse(refresh)
                self.assertTrue(force)
                events.append("small")

            def compile_large(exe, scratch, session, *, force):
                self.assertEqual(exe, nx)
                self.assertTrue(force)
                self.assertNotEqual(scratch, source)
                self.assertEqual(scratch.parent, session)
                (scratch / "app.toml").write_text("rendered", encoding="utf-8")
                events.append("large")

            def export(small, large_dir):
                self.assertEqual(small, output / run_nextion.TFT_NAME)
                self.assertEqual(large_dir, large)
                events.append("export")

            with patch.object(run_nextion, "ROOT", root), \
                 patch.object(run_nextion, "OUTPUT", output), \
                 patch.object(dual, "ROOT", root), \
                 patch.object(run_nextion, "nxwright_path", return_value=nx), \
                 patch.object(run_nextion, "compile_nextion", side_effect=compile_small), \
                 patch.object(run_nextion, "build_sync_800x480", side_effect=compile_large), \
                 patch.object(run_nextion, "_input_fingerprint", return_value="inputs"), \
                 patch.object(run_nextion, "_large_output_paths", return_value=[]), \
                 patch.object(run_nextion, "_write_cache"), \
                 patch.object(run_nextion, "_cache_valid", return_value=True), \
                 patch.object(run_nextion, "snapshot_publication", return_value={}) as backup, \
                 patch.object(run_nextion, "refresh_manifest", side_effect=export):
                run_nextion.force_nextion()
                self.assertFalse(backup.call_args.kwargs["include_releases"])
            self.assertEqual(events, ["small", "large", "export"])
            self.assertEqual(original.read_text(encoding="utf-8"), "original")


if __name__ == "__main__":
    unittest.main()
