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


class PipelineNoCacheTest(unittest.TestCase):
    """Simulated compilers: explicit rebuild, manifest-only reuse, rollback."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="nextion-no-cache-test-")
        self.addCleanup(tmp.cleanup)
        self.root = root = Path(tmp.name)
        self.output = root / ".pio/nextion-output"
        self.output.mkdir(parents=True)
        self.release = root / "nextion/releases/7.0.0"
        self.release.mkdir(parents=True)
        self.source = root / "nextion/tests/NX8048P050_011/7.0.0/source"
        self.source.mkdir(parents=True)
        (self.source / "app.toml").write_text("original", encoding="utf-8")
        self.small = self.output / run_nextion.TFT_NAME
        self.large = [self.output / "800x480/7.0.0" / n
                      for n in ("050.tft", "070.tft")]
        self.calls = []
        self.fail_large = self.fail_export = False

        def start(obj, name, value):
            patcher = patch.object(obj, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)

        for name, value in (("ROOT", root), ("OUTPUT", self.output),
                            ("RELEASE", self.release)):
            start(run_nextion, name, value)
        start(dual, "ROOT", root)
        start(run_nextion, "_output_paths", lambda: [self.small])
        start(run_nextion, "_large_output_paths", lambda: self.large)
        start(run_nextion, "nxwright_path", lambda: root / "nxwright")
        start(dual, "validate_tft", lambda path, model: {"model": model})

        def small(*, refresh, force):
            self.assertFalse(refresh)
            self.calls.append(("small", force))
            self.small.write_bytes(b"new 480")

        def large(nx, source, session, *, force):
            if self.fail_large:
                raise RuntimeError("large compilation failed")
            self.calls.append(("large", force))
            self.assertNotEqual(source, self.source)
            for path in self.large:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"new 800")

        def publish(small_path, large_dir):
            if self.fail_export:
                raise RuntimeError("manifest failed")
            self.calls.append(("manifest", bool(large_dir)))

        start(run_nextion, "compile_nextion", small)
        start(run_nextion, "build_sync_800x480", large)
        start(run_nextion, "refresh_manifest", publish)
        start(run_nextion, "snapshot_publication",
              lambda session, include_releases: {"old": True})
        start(run_nextion, "restore_publication",
              lambda snapshot: self.calls.append(("rollback", True)))

    def test_explicit_rebuild_twice(self):
        run_nextion.compile_all()
        run_nextion.compile_all()
        self.assertEqual(self.calls,
                         [("small", False), ("large", False), ("manifest", True)] * 2)

    def test_force(self):
        run_nextion.force_nextion()
        self.assertEqual(self.calls,
                         [("small", True), ("large", True), ("manifest", True)])
        self.assertEqual((self.source / "app.toml").read_text(encoding="utf-8"),
                         "original")

    def test_manifest_only_tracked_release(self):
        run_nextion.export_local(self.root / ".pio", require_local=False)
        self.assertEqual(self.calls, [("manifest", False)])
        self.assertFalse(self.small.exists())

    def test_missing_local_output_rejected(self):
        with self.assertRaisesRegex(RuntimeError, "Missing fresh Nextion build outputs"):
            run_nextion.export_local(self.root / ".pio", require_local=True)

    def test_failed_build_prevents_export(self):
        self.fail_large = True
        with self.assertRaisesRegex(RuntimeError, "large compilation failed"):
            run_nextion.compile_all()
        self.assertNotIn(("manifest", True), self.calls)

    def test_failed_manifest_rolls_back(self):
        self.fail_export = True
        with self.assertRaisesRegex(RuntimeError, "manifest failed"):
            run_nextion.compile_all()
        self.assertIn(("rollback", True), self.calls)


if __name__ == "__main__":
    unittest.main()
