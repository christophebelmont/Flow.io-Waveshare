#!/usr/bin/env python3
"""Portable, no-nxwright tests for the automatic HMI/source change detector."""
from pathlib import Path
import tempfile
import unittest

import auto_nextion_sync as sync


class AutomaticSyncStateTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.model = sync.MODELS[0]
        self.source = sync.source_path(self.root, self.model)
        self.source.mkdir(parents=True)
        (self.source / "app.toml").write_text('name = "Flowio"\n', encoding="utf-8")
        self.scripts = self.root / "nextion/scripts"
        self.scripts.mkdir(parents=True)
        for name in sync.SMALL_GENERATORS:
            (self.scripts / name).write_text("# renderer\n", encoding="utf-8")
        self.hmi = sync.hmi_path(self.root, self.model)
        self.hmi.parent.mkdir(parents=True)
        self.hmi.write_bytes(b"native-HMI")

    def tearDown(self):
        self.temp.cleanup()

    def test_bootstrap_then_noop_without_churn(self):
        self.assertEqual(sync.classify(self.root, self.model), "bootstrap")
        sync.write(self.root, self.model)
        self.assertEqual(sync.classify(self.root, self.model), "clean")
        before = sync.receipt_path(self.root, self.model).read_bytes()
        sync.write(self.root, self.model)
        self.assertEqual(sync.receipt_path(self.root, self.model).read_bytes(), before)

    def test_hmi_only_and_source_only(self):
        sync.write(self.root, self.model)
        self.hmi.write_bytes(b"changed by Nextion Editor")
        self.assertEqual(sync.classify(self.root, self.model), "hmi")
        sync.write(self.root, self.model)
        (self.source / "pages").mkdir()
        (self.source / "pages/pageHome.nx").write_text("on pageHome.load:\n")
        self.assertEqual(sync.classify(self.root, self.model), "source")

    def test_both_changes_stay_conflicting(self):
        sync.write(self.root, self.model)
        self.hmi.write_bytes(b"editor")
        (self.scripts / "render_nx_switches.py").write_text("# new art\n")
        self.assertEqual(sync.classify(self.root, self.model), "both")

    def test_metadata_is_cross_platform_and_ignores_cache(self):
        sync.write(self.root, self.model)
        cache = self.source / "__pycache__"
        cache.mkdir()
        (cache / "ignored.pyc").write_bytes(b"cache")
        self.assertEqual(sync.classify(self.root, self.model), "clean")
        self.assertEqual(len(sync.fingerprint(self.root, self.model)), 64)

    def test_legacy_and_corrupt_state(self):
        receipt = sync.receipt_path(self.root, self.model)
        receipt.write_text('{"import_format": 1, "hmi_sha256": "abc"}')
        self.assertEqual(sync.classify(self.root, self.model), "bootstrap")
        receipt.write_text('{"import_format": %d, "hmi_sha256": "abc"}' % sync.FORMAT)
        with self.assertRaises(RuntimeError):
            sync.classify(self.root, self.model)


if __name__ == "__main__":
    unittest.main(verbosity=2)
