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

class ComponentLinkTests(unittest.TestCase):
    def setUp(self):
        from validate_hmi import LINK_TARGETS
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.work = self.root / "work"
        self.source = self.work / "source"
        (self.source / "pages").mkdir(parents=True)
        (self.source / "pictures").mkdir()
        self.png = self.work / "approved-wallpaper.png"
        Image.new("RGB", (480, 320), "navy").save(self.png)
        self.picture = self.source / "pictures/picture-0000.png"
        self.picture.write_bytes(self.png.read_bytes())
        (self.work / "wallpaper.json").write_text(json.dumps(dict(
            status="owner-approved", model="small", page="home", width=480,
            height=320, sha256=self.digest(self.png))))
        (self.work / "origin.json").write_text(json.dumps(dict(
            model="small", page="home", page_index=0, create_page=True)))
        (self.source / "app.toml").write_text('pages = ["home"]\npictures = ["picture-0000"]\n')
        self.definition = self.source / "pages/home.page.toml"
        self.definition.write_text('[page]\nname="home"\nw=480\nh=320\npic="picture-0000"\n'
                                   '[[component]]\nname="pump"\n')
        self.events = self.source / "pages/home.nx"
        self.events.write_text("on pump.touch_release:\n  // test only\n")
        self.targets = {}
        for target, prefix in LINK_TARGETS.items():
            path = self.root / prefix / (target + ".cpp")
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("// simulated implementation\n")
            self.targets[target] = dict(status="verified", evidence=[dict(
                path=path.relative_to(self.root).as_posix(),
                sha256=self.digest(path), lines=[1, 1])])
        import copy
        contract = dict(type="bool", unit="none", conversion="identity", validity="known state",
                        permissions="configured", safety="server", confirmation="actual state")
        self.review = dict(page="home", model="small", page_sha256=self.digest(self.definition),
                           events_sha256=self.digest(self.events),
                           event_review="Test-only event inspection", event_components=["pump"],
                           components={"pump": dict(access="READ_WRITE", purpose="pump toggle",
                               directions={d: dict(contract, targets=copy.deepcopy(self.targets))
                                           for d in ("read", "write")})})

    @staticmethod
    def digest(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()

    def check(self):
        from validate_hmi import validate_component_links
        return validate_component_links(self.root, self.work, self.source, self.review)

    def test_both_directions_and_three_targets(self):
        result = self.check()
        self.assertEqual(result["status"], "SOURCE_REVIEW_COMPLETE")
        self.assertFalse(result["runtime_tested"])
        self.assertEqual(self.png.read_bytes(), self.picture.read_bytes())

    def test_missing_access_returns_proposal(self):
        result = self.review["components"]["pump"]["directions"]["write"]["targets"]["remotedisplay"]
        result.update(status="missing", proposal="Add validated command forwarding")
        report = self.check()
        self.assertEqual(report["status"], "PROPOSALS_REQUIRED")
        self.assertEqual(report["missing"][0]["target"], "remotedisplay")

    def test_absent_component_review_is_rejected(self):
        self.review["components"].clear()
        with self.assertRaisesRegex(ValueError, "exactly changed"):
            self.check()

    def test_missing_transport_is_rejected(self):
        del self.review["components"]["pump"]["directions"]["read"]["targets"]["uart"]
        with self.assertRaisesRegex(ValueError, "Missing transport"):
            self.check()

    def test_changed_firmware_invalidates_review(self):
        (self.root / self.targets["flowio"]["evidence"][0]["path"]).write_text("// changed")
        with self.assertRaisesRegex(ValueError, "Stale"):
            self.check()

    def test_changed_events_invalidate_review(self):
        self.events.write_text("// changed")
        with self.assertRaisesRegex(ValueError, "modified page"):
            self.check()

    def test_changed_wallpaper_is_rejected(self):
        Image.new("RGB", (480, 320), "red").save(self.picture)
        with self.assertRaisesRegex(ValueError, "byte-for-byte"):
            self.check()

    def test_unchanged_component_is_not_reaudited(self):
        (self.work / "origin.json").write_text(json.dumps(dict(
            model="small", page="home", page_index=0, create_page=False)))
        (self.work / "inventory.json").write_text(json.dumps(dict(pages=[dict(
            name="home", components=[dict(name="pump")], events_sha256=self.digest(self.events))])))
        self.review["components"].clear()
        self.assertEqual(self.check()["reviewed_components"], [])

    def test_unchanged_component_stale_dependency_requires_review(self):
        from validate_hmi import build_review_plan, validate_component_links
        result = validate_component_links(self.root, self.work, self.source, self.review,
                                         registry=dict(schema=1, model="small", page="home", components={}))
        registry = result["contract_registry"]
        (self.work / "origin.json").write_text(json.dumps(dict(
            model="small", page="home", page_index=0, create_page=False)))
        (self.work / "inventory.json").write_text(json.dumps(dict(pages=[dict(
            name="home", components=[dict(name="pump")], events_sha256=self.digest(self.events))])))
        review, plan = build_review_plan(self.root, self.work, self.source, registry)
        self.assertEqual(plan["stale_dependencies"], [])
        (self.root / self.targets["flowio"]["evidence"][0]["path"]).write_text("// changed")
        review, plan = build_review_plan(self.root, self.work, self.source, registry)
        self.assertEqual(plan["stale_dependencies"], ["pump"])
        with self.assertRaisesRegex(ValueError, "require review"):
            validate_component_links(self.root, self.work, self.source, review, registry=registry)

    def test_runtime_scenario_only_explicit_reviewed_cases(self):
        from validate_hmi import generate_runtime_scenario
        case = dict(name="pump-off", steps=[dict(send="pump.val=0")], values={"pump.val": 0})
        registry = dict(model="small", page="home", components={
            "pump": dict(contract=dict(runtime_cases=[case])),
            "removed": dict(contract=dict(runtime_cases=[case]))})
        self.assertEqual(generate_runtime_scenario(registry, "small", "home", {"pump"})["cases"], [case])
        with self.assertRaises(ValueError):
            generate_runtime_scenario(registry, "small", "home")
        with self.assertRaises(ValueError):
            generate_runtime_scenario(registry, "small", "other")

    def test_plan_generates_hashes_and_shared_evidence(self):
        from validate_hmi import build_review_plan, validate_component_links
        result = validate_component_links(self.root, self.work, self.source, self.review,
                                         registry=dict(schema=1, model="small", page="home", components={}))
        registry = result["contract_registry"]
        review, plan = build_review_plan(self.root, self.work, self.source, registry)
        self.assertEqual(review["page_sha256"], self.digest(self.definition))
        self.assertEqual(len(review["evidence_catalog"]), 3)
        self.assertEqual(plan["reuse_contracts"], ["pump"])
        self.assertEqual(plan["contracts_required"], [])
        self.assertTrue(plan["events_require_review"])
        review.update(event_review="Reviewed simulator fixture", event_components=["pump"])
        result = validate_component_links(self.root, self.work, self.source, review, registry=registry)
        self.assertEqual(result["reused_contracts"], ["pump"])

    def test_evidence_aliases_are_checked(self):
        from validate_hmi import validate_component_links
        catalog = {k: v["evidence"][0] for k, v in self.targets.items()}
        self.review["evidence_catalog"] = catalog
        for direction in self.review["components"]["pump"]["directions"].values():
            for target, value in direction["targets"].items():
                value["evidence"] = [target]
        self.assertEqual(self.check()["status"], "SOURCE_REVIEW_COMPLETE")
        catalog["uart"]["sha256"] = "incorrect"
        with self.assertRaisesRegex(ValueError, "Stale"):
            self.check()

    def test_blank_line_reuse_legacy_migration_and_real_change(self):
        import shutil
        from validate_hmi import (contract_context, contract_signature, reusable_contract,
                                  event_digest, geometry_signature, geometry_record_matches)
        old = self.work / "baseline"
        shutil.copytree(self.source, old)
        component = dict(name="pump", type="text", x=1, y=1, font="old")
        record = dict(contract=self.review["components"]["pump"],
                      signature=contract_signature(component, contract_context(self.root, old, legacy=True), legacy=True))
        baseline = (old, component, contract_context(self.root, old, legacy=True), contract_context(self.root, old))
        self.events.write_text(self.events.read_text()+"\n")
        self.assertEqual(event_digest(self.events), event_digest(old/"pages/home.nx"))
        moved = dict(component, font="new", x=2)
        self.assertTrue(reusable_contract(self.root, self.source, moved, record,
                                        contract_context(self.root, self.source), baseline))
        spec = {"kind":"visual"}
        wall = self.digest(self.png)
        geo = dict(spec=spec, signature=geometry_signature(old, {"pump":component}, "pump", spec,
                    wall, self.digest(old/"pages/home.nx")))
        self.assertTrue(geometry_record_matches(self.source, {"pump":component}, "pump", geo,
                        wall, self.events, old/"pages/home.nx"))
        self.events.write_text("on pump.touch_release:\n  printh 01\n")
        self.assertFalse(reusable_contract(self.root, self.source, moved, record,
                                         contract_context(self.root, self.source), baseline))
        self.assertFalse(geometry_record_matches(self.source, {"pump":component}, "pump", geo,
                         wall, self.events, old/"pages/home.nx"))
        self.assertTrue(reusable_contract(self.root, self.source, moved, record,
                        contract_context(self.root,self.source), baseline, "home"))
        self.assertFalse(reusable_contract(self.root, self.source, dict(moved, txt="different"), record,
                        contract_context(self.root,self.source), baseline, "home"))
        (self.root / self.targets["flowio"]["evidence"][0]["path"]).write_text("changed firmware")
        self.assertFalse(reusable_contract(self.root, self.source, moved, record,
                        contract_context(self.root,self.source), baseline, "home"))


if __name__ == "__main__":
    unittest.main()
