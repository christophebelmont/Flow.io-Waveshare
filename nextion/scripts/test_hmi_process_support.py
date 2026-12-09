"""Portable regression checks for token-saving helpers; never grant fake approvals."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock

from PIL import Image
import hmi_process_support as support


class ProcessSupportTests(unittest.TestCase):
    def test_exact_delta_native_crop(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            before, after = root / "before.png", root / "after.png"
            im = Image.new("RGB", (10, 8))
            im.save(before)
            im.putpixel((3, 4), (0, 0, 1))
            im.save(after)
            self.assertEqual(support.pixel_delta(before, after, root / "crop"),
                             dict(bbox=(3, 4, 4, 5), changed_pixels=1, total_pixels=80))
            with Image.open(root / "crop/after.png") as crop:
                self.assertEqual(crop.size, (1, 1))
            self.assertEqual(support.pixel_delta(before, before)["changed_pixels"], 0)
            im.crop((0, 0, 8, 5)).save(after)
            with self.assertRaises(ValueError):
                support.pixel_delta(before, after)

    def test_visual_delta_preserves_each_preview(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            baseline, stage = root / "baseline", root / "stage"
            inputs = []
            for directory, color in ((baseline, 0), (stage, 255)):
                (directory / "previews").mkdir(parents=True)
                (directory / "runtime-validation").mkdir()
                (directory / "runtime-validation/scenario.json").write_text(
                    json.dumps(dict(model="test", page="home", cases=[])))
                previews = {}
                for index, name in enumerate(("one.png", "two.png")):
                    path = directory / "previews" / name
                    im = Image.new("RGB", (4, 4))
                    im.putpixel((index, index), (color, 0, 0))
                    im.save(path)
                    previews["previews/" + name] = support.digest(path)
                inputs.append(dict(fabrication_sha256=str(color), runtime_files={}, previews=previews))
            with mock.patch.object(support, "visual_inputs", side_effect=[inputs[1], inputs[0]]):
                result = support.visual_delta(stage, baseline)
            self.assertEqual(result["changed"], 2)
            for name in ("one.png", "two.png"):
                for artifact in ("before.png", "after.png", "delta.png"):
                    self.assertTrue((stage / "visual-delta/preview" / name / artifact).is_file())

    def test_review_template_never_self_approves_and_stale_proof_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            inputs = dict(fabrication_sha256="a", wallpaper_sha256="b",
                          runtime_files={"capture.png": "c"}, previews={"preview.png": "d"})
            with mock.patch.object(support, "visual_inputs", return_value=inputs):
                template = support.review_template(root)
                self.assertFalse(json.loads(template.read_text())["visual_comparison_passed"])
                sha = support.digest(template)
                out = root / "review.json"
                with self.assertRaises(ValueError):
                    support.compose_review(root, out, "agent", "observed", sha,
                                           visual_passed=True, runtime_passed=False)
                support.compose_review(root, out, "agent", "observed", sha,
                                       visual_passed=True, runtime_passed=True)
                self.assertEqual(json.loads(out.read_text())["runtime_files"], inputs["runtime_files"])
                template.write_text("{}")
                with self.assertRaises(ValueError):
                    support.compose_review(root, out, "agent", "observed", sha,
                                           visual_passed=True, runtime_passed=True)

    def test_dependency_index_exact_names(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "native"
            (root / "src").mkdir()
            source.mkdir()
            (root / "src/test.cpp").write_text('send("tPH.val");\nsend("tPH2.val");\n')
            (source / "page.nx").write_text("tPH.val=1\n")
            hits = support.dependency_candidates(root, source, ["tPH", "unknown"])
            self.assertEqual(len(hits["tPH"]), 2)
            self.assertEqual(hits["unknown"], [])
            native = support.dependency_candidates(root, source, ["tPH"], firmware_names=[])
            self.assertEqual([h["scope"] for h in native["tPH"]], ["native"])
            mixed = support.dependency_candidates(root, source, ["tPH", "tPH2"], firmware_names=["tPH2"])
            self.assertEqual([h["scope"] for h in mixed["tPH"]], ["native"])
            self.assertEqual([h["scope"] for h in mixed["tPH2"]], ["firmware"])

    def test_catalog_preserves_native_ids(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "pictures").mkdir()
            (root / "pages").mkdir()
            (root / "app.toml").write_text('pages=["home"]\npictures=["a","b"]\n')
            (root / "pages/home.page.toml").write_text('[[component]]\nname="pump"\npic="a"\n')
            for name in ["a", "b"]:
                Image.new("RGB", (2, 1)).save(root / "pictures" / (name + ".png"))
            result = support.component_catalog(root)
            self.assertEqual(result["duplicates"], [["a", "b"]])
            self.assertEqual(result["pages"]["home"][0]["pictures"], ["a"])
            self.assertTrue((root / "pictures/b.png").is_file())

    def test_summary_excludes_large_maps(self):
        report = dict(status="OK", visual_review_inputs={"runtime_files":{"a.png":"sha"}},
                      transfer={"upload_blobs":{"sha":["a","b"]},"upload_bytes":100})
        result = support.summary(report)
        self.assertEqual(result["captures"], 1)
        self.assertEqual(result["upload_blobs"], 1)
        self.assertNotIn("visual_review_inputs", result)
        self.assertNotIn("transfer", result)


if __name__ == "__main__":
    unittest.main()
