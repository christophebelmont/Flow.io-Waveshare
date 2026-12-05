import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from PIL import Image
from validate_hmi import validate

class WallpaperValidationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.skins = self.root / "nextion/skins"
        self.skins.mkdir(parents=True)
        self.png = self.root / "approved-wallpaper.png"
        Image.new("RGB", (800, 480), "navy").save(self.png)
        self.lock = dict(status="owner-approved", page="pageHomeAnim",
                         width=800, height=480, model="NX8048P050_011", path=str(self.png),
                         sha256=hashlib.sha256(self.png.read_bytes()).hexdigest())
        self.write_lock()

    def write_lock(self):
        (self.root / "wallpaper.json").write_text(json.dumps(self.lock), encoding="utf-8")

    def test_native_png_lock_both_sizes(self):
        from validate_hmi import check_native_png, lock_background
        for size in ((480, 320), (800, 480)):
            Image.new("RGB", size).save(self.png)
            digest = check_native_png(self.png, size)
            lock = lock_background(self.png, size, "home", "model", digest)
            self.assertEqual(lock["sha256"], digest)
            with self.assertRaises(ValueError):
                lock_background(self.png, size, "home", "model", "wrong")
            with self.assertRaises(ValueError):
                check_native_png(self.png, (1, 1))

    def test_phase_two_new_hmi_import_and_reuse(self):
        from unittest.mock import patch
        import hmi_reference as hmi
        for model, size in ((hmi.SMALL, (480, 320)), (hmi.BIG, (800, 480))):
            with self.subTest(model=model), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                dest = root / "new" / "new.HMI"
                dest.mkdir(parents=True)
                (dest / "origin.json").write_text(json.dumps(dict(model=model, hmi="new.HMI", page="home", create_hmi=True, create_page=True, resolution=size)))
                png = root / "input.png"
                Image.new("RGB", size).save(png)
                digest = hashlib.sha256(png.read_bytes()).hexdigest()
                with patch.object(hmi, "EDIT_ROOT", root), patch("builtins.input", side_effect=AssertionError("Unexpected question")):
                    hmi.prepare_wallpaper(model, png=png, hmi="new.HMI")
                    self.assertFalse((dest / "wallpaper.json").exists())
                    hmi.prepare_wallpaper(model, png=png, approved_sha=digest, hmi="new.HMI")
                    self.assertEqual((dest / "approved-wallpaper.png").read_bytes(), png.read_bytes())
                    hmi.prepare_wallpaper(model, hmi="new.HMI")
                    Image.new("RGB", size, "red").save(dest / "approved-wallpaper.png")
                    with self.assertRaises(ValueError):
                        hmi.prepare_wallpaper(model, hmi="new.HMI")

    def test_existing_background_can_be_smaller_than_page(self):
        from validate_hmi import native_background, check_native_png
        source = self.root / "source"
        (source / "pages").mkdir(parents=True)
        (source / "pictures").mkdir()
        (source / "app.toml").write_text('pages = ["home"]\npictures = ["picture-0001"]\n')
        (source / "pages/home.page.toml").write_text('[page]\nw = 800\nh = 480\npic = "picture-0001"\n')
        png = source / "pictures/picture-0001.png"
        Image.new("RGB", (320, 240)).save(png)
        self.assertEqual(native_background(source, "home"), png)
        with self.assertRaises(ValueError):
            check_native_png(png, (800, 480))

    def test_phase_two_lock_is_used_by_validator(self):
        from validate_hmi import lock_background
        target = self.root / "approved-wallpaper.png"
        target.write_bytes(self.png.read_bytes())
        lock = self.root / "wallpaper.json"
        lock.write_text(json.dumps(lock_background(target, (800, 480), "pageHomeAnim", "NX8048P050_011", self.lock["sha256"])))
        self.assertEqual(validate(self.root)["approved_wallpaper"]["status"], "FAIL")
        self.assertEqual(validate(self.root, target, wallpaper_lock=lock)["extracted_wallpaper"]["status"], "OK")
        Image.new("RGB", (800, 480), "red").save(target)
        self.assertEqual(validate(self.root, wallpaper_lock=lock)["approved_wallpaper"]["status"], "FAIL")

    def test_phase_two_visual_review_and_approval(self):
        from unittest.mock import patch
        import hmi_reference as hmi
        for model, size in ((hmi.SMALL, (480, 320)), (hmi.BIG, (800, 480))):
            with self.subTest(model=model), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                dest = root / model
                source = dest / "source"
                (source / "pages").mkdir(parents=True)
                (source / "pictures").mkdir()
                (source / "app.toml").write_text('pages = ["home"]\npictures = ["picture-0001"]\n')
                (source / "pages/home.page.toml").write_text('[page]\npic = "picture-0001"\n')
                current = source / "pictures/picture-0001.png"
                Image.new("RGB", size).save(current)
                (dest / "origin.json").write_text(json.dumps(dict(page="home", model=model)))
                (dest / "inventory.json").write_text(json.dumps(dict(resolution=size)))
                candidate = root / "candidate.png"
                Image.new("RGB", size, "blue").save(candidate)
                digest = hashlib.sha256(candidate.read_bytes()).hexdigest()
                with patch.object(hmi, "EDIT_ROOT", root), patch("PIL.Image.Image.show") as viewer, patch("builtins.input", side_effect=["i", str(candidate)]):
                    hmi.prepare_wallpaper(model, show=True)
                    self.assertEqual(viewer.call_count, 2)
                    self.assertFalse((dest / "wallpaper.json").exists())
                    hmi.prepare_wallpaper(model, png=candidate, approved_sha=digest)
                    self.assertEqual(viewer.call_count, 2)
                    hmi.prepare_wallpaper(model, show=True)
                    self.assertEqual(viewer.call_count, 2)
                    self.assertEqual((dest / "approved-wallpaper.png").read_bytes(), candidate.read_bytes())

    def test_valid(self):
        result = validate(self.root, self.png, wallpaper_lock=self.root / "wallpaper.json")
        self.assertEqual(result["approved_wallpaper"]["status"], "OK")
        self.assertEqual(result["extracted_wallpaper"]["status"], "OK")

    def test_missing(self):
        self.png.unlink()
        self.assertEqual(validate(self.root, wallpaper_lock=self.root / "wallpaper.json")["approved_wallpaper"]["status"], "FAIL")

    def test_changed(self):
        Image.new("RGB", (800, 480), "red").save(self.png)
        self.assertEqual(validate(self.root, wallpaper_lock=self.root / "wallpaper.json")["approved_wallpaper"]["status"], "FAIL")

    def test_wrong_resolution_even_with_matching_hash(self):
        Image.new("RGB", (480, 320)).save(self.png)
        self.lock["sha256"] = hashlib.sha256(self.png.read_bytes()).hexdigest()
        self.write_lock()
        self.assertEqual(validate(self.root, wallpaper_lock=self.root / "wallpaper.json")["approved_wallpaper"]["status"], "FAIL")

    def test_unapproved(self):
        self.lock["status"] = "draft"
        self.write_lock()
        self.assertEqual(validate(self.root, wallpaper_lock=self.root / "wallpaper.json")["approved_wallpaper"]["status"], "FAIL")

    def test_extracted_one_pixel_changed(self):
        other = self.root / "extracted.png"
        with Image.open(self.png) as im:
            im.putpixel((400, 240), (255, 0, 0))
            im.save(other)
        self.assertEqual(validate(self.root, other, wallpaper_lock=self.root / "wallpaper.json")["extracted_wallpaper"]["status"], "FAIL")

    def test_missing_extraction_is_not_success(self):
        self.assertEqual(validate(self.root, wallpaper_lock=self.root / "wallpaper.json")["extracted_wallpaper"]["status"], "SKIP")


    def gauge_layout(self):
        from hmi_geometry import gauge_angle, needle_tip
        gauges = []
        for name in ("ph", "orp", "pressure"):
            g = dict(name=name, minimum=0, maximum=4, center=[100, 100],
                     radius=50, start_angle=180, sweep=180,
                     graduations=[0, 1, 2, 3, 4], thresholds=[1.2])
            g["samples"] = [
                dict(value=v, tip=needle_tip(g["center"], g["radius"],
                     gauge_angle(v, 0, 4, 180, 180)))
                for v in (0, 1, 2, 3, 4, 1.2)]
            gauges.append(g)
        return dict(width=800, height=480,
                    wallpaper_sha256=self.lock["sha256"], gauges=gauges)

    def gauge_status(self, data):
        path = self.root / "layout.json"
        path.write_text(json.dumps(data), encoding="utf-8")
        return validate(self.root, self.png, path, wallpaper_lock=self.root / "wallpaper.json")["gauges"]["status"]

    def test_gauge_samples_complete(self):
        self.assertEqual(self.gauge_status(self.gauge_layout()), "OK")

    def test_gauge_missing_threshold_sample(self):
        data = self.gauge_layout()
        data["gauges"][0]["samples"].pop()
        self.assertEqual(self.gauge_status(data), "FAIL")

    def test_gauge_wrong_needle_tip(self):
        data = self.gauge_layout()
        data["gauges"][0]["samples"][0]["tip"] = [0, 0]
        self.assertEqual(self.gauge_status(data), "FAIL")

    def test_gauge_missing_graduations(self):
        data = self.gauge_layout()
        del data["gauges"][0]["graduations"]
        self.assertEqual(self.gauge_status(data), "FAIL")

if __name__ == "__main__":
    unittest.main()
