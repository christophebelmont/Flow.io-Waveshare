#!/usr/bin/env python3
"""Read-only regression checks for Nextion Editor sync decisions."""
from pathlib import Path
import sys
import tempfile
import unittest

from PIL import Image

from run_nextion import (_toml_source_covers_editor, _nx_picture_refs_equal,
                         _generated_picture_matches)


class SyncReconciliationTest(unittest.TestCase):
    def test_toml_source_only_and_shared_changes(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            base, source, editor = [root / name for name in ("base", "source", "editor")]
            base.write_text('name = "old"\n[page]\nx = 120\ny = 8\n', encoding="utf-8")
            source.write_text('name = "validated"\n[page]\nx = 159\ny = 9\n', encoding="utf-8")
            editor.write_text('name = "Editor"\n[page]\nx = 159\ny = 8\n', encoding="utf-8")
            self.assertTrue(_toml_source_covers_editor(base, source, editor,
                                                       ignored_keys={("name",)}))
            self.assertFalse(_toml_source_covers_editor(base, source, editor))
            editor.write_text('name = "Editor"\n[page]\nx = 159\ny = 99\n', encoding="utf-8")
            self.assertFalse(_toml_source_covers_editor(base, source, editor,
                                                        ignored_keys={("name",)}))

    def test_symbolic_picture_refs(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            local, editor = root / "local.nx", root / "editor.nx"
            local.write_text("xpic 1,2,3,4,0,0,14\n", encoding="utf-8")
            editor.write_text("xpic 1,2,3,4,0,0,@pic(picture-0014)\n", encoding="utf-8")
            pictures = [f"picture-{i:04d}" for i in range(36)]
            self.assertTrue(_nx_picture_refs_equal(local, editor, pictures))
            editor.write_text("xpic 1,2,3,4,0,0,@pic(picture-0015)\n", encoding="utf-8")
            self.assertFalse(_nx_picture_refs_equal(local, editor, pictures))
            with self.assertRaises(RuntimeError):
                _nx_picture_refs_equal(local, editor, pictures[:10])

    def test_generated_image_comparison(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            generated, editor, diff = (root / "generated.png", root / "editor.png",
                                       root / "difference.png")
            Image.new("RGB", (16, 16), (101, 151, 201)).save(generated)
            Image.new("RGB", (16, 16), (108, 153, 195)).save(editor)
            self.assertTrue(_generated_picture_matches(generated, editor, diff, Path(sys.executable))[0])
            updated = Image.open(editor).convert("RGB")
            updated.putpixel((8, 8), (255, 0, 0))
            updated.save(editor)
            self.assertFalse(_generated_picture_matches(generated, editor, diff, Path(sys.executable))[0])
            self.assertTrue(diff.exists())
            Image.new("RGB", (15, 16), (101, 151, 201)).save(editor)
            self.assertFalse(_generated_picture_matches(generated, editor, diff, Path(sys.executable))[0])


if __name__ == "__main__":
    unittest.main(verbosity=2)
