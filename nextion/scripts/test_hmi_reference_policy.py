#!/usr/bin/env python3
"""Fast, fully portable guard tests for the HMI-authoritative pipeline."""
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import hmi_reference as hmi


class AuthorityTests(unittest.TestCase):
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
