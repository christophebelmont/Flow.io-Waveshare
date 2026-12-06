#!/usr/bin/env python3
"""Exercise the Editor provenance guard against a real isolated Git history."""
from pathlib import Path
import os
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
                source = root / f"nextion/releases/7.0.0/FlowIO_Nextion_{model}-7.0.0/source/app.toml"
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
            source = root / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source"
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


class UnifiedPipelineTest(unittest.TestCase):
    """Simulated compilers, actual cache files/hashes and orchestration."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = root = Path(tmp.name)
        out = root / ".pio/nextion-output"
        out.mkdir(parents=True)
        release = root / "nextion/releases/7.0.0"
        release.mkdir(parents=True)
        self.small = out / run_nextion.TFT_NAME
        self.large = [out / "800x480/7.0.0" / name
                      for name in ("050.tft", "070.tft", "shared.HMI")]
        self.fp = ["small-1", "large-1"]
        self.events, self.exports, self.restores = [], [], []
        self.fail_large = self.fail_export = False

        def start(obj, name, value):
            context = patch.object(obj, name, value)
            context.start()
            self.addCleanup(context.stop)

        for name, value in (("ROOT", root), ("OUTPUT", out),
                            ("CACHE_RECORD", out / "nxwright-build-cache.json"),
                            ("RELEASE", release)):
            start(run_nextion, name, value)
        start(dual, "ROOT", root)
        self.source = run_nextion.large_source_path()
        self.source.mkdir(parents=True)
        (self.source / "app.toml").write_text("original", encoding="utf-8")
        start(run_nextion, "_input_fingerprint",
              lambda source=None: self.fp[0 if source is None else 1])
        start(run_nextion, "_output_paths", lambda: [self.small])
        start(run_nextion, "_large_output_paths", lambda: self.large)
        start(run_nextion, "nxwright_path", lambda: root / "nxwright")
        start(run_nextion, "compile_nextion", self.compile_small)
        start(run_nextion, "build_sync_800x480", self.compile_large)
        start(run_nextion, "snapshot_publication",
              lambda session, include_releases: {"old": "binary"})
        start(run_nextion, "restore_publication",
              lambda snapshot: self.restores.append(snapshot))
        start(run_nextion, "refresh_manifest", self.export)
        env = patch.dict(os.environ, {"FLOW_NEXTION_FORCE_BUILD": ""})
        env.start()
        self.addCleanup(env.stop)

    def compile_small(self, *, refresh, force):
        self.assertFalse(refresh)
        if not force and run_nextion._reuse_verified_build(self.fp[0]):
            return
        self.events.append(("small", force))
        self.small.write_bytes(self.fp[0].encode())
        run_nextion._record_verified_build(self.fp[0])

    def compile_large(self, nx, source, session, *, force):
        self.events.append(("large", force))
        self.assertNotEqual(source, self.source)
        (source / "app.toml").write_text("rendered", encoding="utf-8")
        for path in self.large:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes((path.name + self.fp[1]).encode())
        if self.fail_large:
            raise RuntimeError("large compilation failed")

    def export(self, small, large):
        self.exports.append((small, large))
        if self.fail_export:
            raise RuntimeError("manifest failed")

    def manifest(self, required=False):
        with tempfile.TemporaryDirectory(dir=self.root / ".pio") as folder:
            run_nextion.export_local(Path(folder), require_local=required)

    def test_cold_and_warm_build(self):
        run_nextion.compile_all()
        run_nextion.compile_all()
        self.assertEqual(self.events, [("small", False), ("large", False)])
        self.assertEqual(len(self.exports), 2)

    def test_small_changed_only(self):
        run_nextion.compile_all()
        self.events.clear()
        self.fp[0] = "small-2"
        run_nextion.compile_all()
        self.assertEqual(self.events, [("small", False)])

    def test_large_changed_only(self):
        run_nextion.compile_all()
        self.events.clear()
        self.fp[1] = "large-2"
        run_nextion.compile_all()
        self.assertEqual(self.events, [("large", False)])

    def test_force(self):
        run_nextion.compile_all()
        self.events.clear()
        run_nextion.force_nextion()
        self.assertEqual(self.events, [("small", True), ("large", True)])
        self.assertEqual((self.source / "app.toml").read_text(encoding="utf-8"),
                         "original")

    def test_manifest_cold(self):
        self.manifest()
        self.assertEqual(self.exports, [(run_nextion.RELEASE / run_nextion.TFT_NAME, None)])
        self.assertFalse(self.events)

    def test_manifest_after_force(self):
        run_nextion.force_nextion()
        self.manifest()
        self.assertEqual(self.exports[-1], (self.small, dual.output_dir(run_nextion.VERSION)))

    def test_corrupt_070_fallback_pair(self):
        run_nextion.compile_all()
        self.large[1].write_bytes(b"bad")
        self.manifest()
        self.assertEqual(self.exports[-1], (self.small, None))
        self.events.clear()
        run_nextion.compile_all()
        self.assertEqual(self.events, [("large", False)])

    def test_missing_050_fallback_pair(self):
        run_nextion.compile_all()
        self.large[0].unlink()
        self.manifest()
        self.assertIsNone(self.exports[-1][1])

    def test_corrupt_cache(self):
        run_nextion.compile_all()
        run_nextion._large_cache_record().write_text("{", encoding="utf-8")
        self.manifest()
        self.assertIsNone(self.exports[-1][1])

    def test_failed_large_no_export(self):
        run_nextion.compile_all()
        self.events.clear()
        self.exports.clear()
        self.fail_large = True
        with self.assertRaisesRegex(RuntimeError, "large compilation failed"):
            run_nextion.force_nextion()
        self.assertFalse(self.exports)
        self.assertFalse(run_nextion._large_cache_record().exists())

    def test_failed_export_rollback(self):
        self.fail_export = True
        with self.assertRaisesRegex(RuntimeError, "manifest failed"):
            run_nextion.compile_all()
        self.assertEqual(self.restores, [{"old": "binary"}])

    def test_required_invalid(self):
        with self.assertRaisesRegex(RuntimeError, "rebuild required"):
            self.manifest(True)
        self.assertFalse(self.exports)

    def test_stale_input_manifest(self):
        run_nextion.compile_all()
        self.fp[1] = "large-2"
        self.manifest()
        self.assertIsNone(self.exports[-1][1])

    def test_env_force(self):
        run_nextion.compile_all()
        self.events.clear()
        with patch.dict(os.environ, {"FLOW_NEXTION_FORCE_BUILD": "1"}):
            run_nextion.compile_all()
        self.assertEqual(self.events, [("small", False), ("large", False)])


if __name__ == "__main__":
    unittest.main()
