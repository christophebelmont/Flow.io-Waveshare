#!/usr/bin/env python3
"""Exercise the actual run_nextion auto-sync coordinator without hardware.

Mocks only full nxwright compilation and publication, using temporary source
trees, real HMI bytes and the real tracked-fingerprint decision state.
"""
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import auto_nextion_sync as tracking
import build_nextion_800x480 as dual
import run_nextion


class CoordinatorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        scripts = self.root / "nextion/scripts"
        scripts.mkdir(parents=True)
        for name in set(tracking.SMALL_GENERATORS + tracking.LARGE_GENERATORS):
            (scripts / name).write_text("# renderer\n", encoding="utf-8")
        for model in tracking.MODELS:
            source = tracking.source_path(self.root, model)
            source.mkdir(parents=True)
            (source / "app.toml").write_text('name = "Nextion"\n', encoding="utf-8")
            hmi = tracking.hmi_path(self.root, model)
            hmi.parent.mkdir(parents=True, exist_ok=True)
            hmi.write_bytes(b"BASE" * 2048)
            tracking.write(self.root, model)
        from nextion_tft_selection import DEVICE_IDS
        import struct
        for model, device in DEVICE_IDS.items():
            data = bytearray(4096)
            struct.pack_into("<HH", data, 0xc, *((480, 320) if model == tracking.MODELS[0] else (800, 480)))
            data[0x2e:0x32] = device
            (self.root / "nextion/releases/7.0.0" / f"FlowIO_Nextion_{model}-7.0.0.tft").write_bytes(data)
        self.patches = [
            mock.patch.object(run_nextion, "ROOT", self.root),
            mock.patch.object(run_nextion, "SOURCE", tracking.source_path(self.root, tracking.MODELS[0])),
            mock.patch.object(run_nextion, "RELEASE", self.root / "nextion/releases/7.0.0"),
            mock.patch.object(run_nextion, "OUTPUT", self.root / ".pio/nextion-output"),
            mock.patch.object(run_nextion, "snapshot_publication", return_value={}),
            mock.patch.object(run_nextion, "export_local"),
            mock.patch.object(run_nextion, "build_all"),
            mock.patch.object(dual, "ROOT", self.root),
        ]
        for patcher in self.patches:
            patcher.start()
        self.build = self.patches[-2].get_original if False else run_nextion.build_all

    def tearDown(self):
        for patcher in reversed(self.patches):
            patcher.stop()
        self.temp.cleanup()

    def test_source_change_updates_hmi_and_receipt(self):
        small = tracking.MODELS[0]
        source = tracking.source_path(self.root, small)
        (source / "pages").mkdir()
        (source / "pages/pageHome.nx").write_text("on pageHome.load:\n")
        built = self.root / ".pio/nextion-output" / run_nextion.HMI_NAME
        built.parent.mkdir(parents=True)
        built.write_bytes(b"FROM-SOURCE" * 1024)
        run_nextion.auto_nextion()
        self.assertEqual(tracking.hmi_path(self.root, small).read_bytes(), built.read_bytes())
        self.assertEqual(tracking.classify(self.root, small), "clean")
        self.assertEqual(tracking.classify(self.root, tracking.MODELS[1]), "clean")

    def test_editor_only_calls_importer(self):
        model = tracking.MODELS[0]
        tracking.hmi_path(self.root, model).write_bytes(b"EDITOR" * 2048)
        with mock.patch.object(run_nextion, "sync_editor") as importer:
            run_nextion.auto_nextion()
            importer.assert_called_once_with()
        self.assertEqual(tracking.classify(self.root, model), "clean")

    def test_concurrent_conflict_never_changes_receipt(self):
        model = tracking.MODELS[0]
        tracking.hmi_path(self.root, model).write_bytes(b"EDITOR" * 2048)
        (tracking.source_path(self.root, model) / "app.toml").write_text('name = "Other"\n')
        receipt = tracking.receipt_path(self.root, model)
        before = receipt.read_bytes()
        with mock.patch.object(run_nextion, "sync_editor",
                               side_effect=RuntimeError("true conflict")):
            with self.assertRaisesRegex(RuntimeError, "true conflict"):
                run_nextion.auto_nextion()
        self.assertEqual(receipt.read_bytes(), before)
        self.assertEqual(tracking.classify(self.root, model), "both")

    def test_noop_does_not_change_tracked_hmi_or_receipt(self):
        model = tracking.MODELS[0]
        receipt = tracking.receipt_path(self.root, model)
        original = (receipt.read_bytes(), tracking.hmi_path(self.root, model).read_bytes())
        run_nextion.auto_nextion()
        self.assertEqual((receipt.read_bytes(),
                          tracking.hmi_path(self.root, model).read_bytes()), original)


if __name__ == "__main__":
    unittest.main(verbosity=2)
