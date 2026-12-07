#!/usr/bin/env python3
"""Fast, fully portable guard tests for the HMI-authoritative pipeline."""
from pathlib import Path
import tempfile
import runpy
import sys
import unittest
from unittest import mock

import hmi_reference as hmi


class AuthorityTests(unittest.TestCase):
    def test_exact_reference_import_scope(self):
        ref = {"commit": "a" * 40, "pages": {"settings": {".nx": "b" * 64, ".page.toml": "c" * 64}}}
        self.assertEqual(hmi.locked_reference_pages({"reference_import": ref}, ["home", "settings"]), ref["pages"])
        with self.assertRaises(ValueError):
            hmi.locked_reference_pages({"reference_import": ref}, ["home"])
        with self.assertRaises(ValueError):
            hmi.locked_reference_pages({"reference_import": ref}, ["home", "settings", "pageHomeAnim"])
        ref["pages"]["settings"][".nx"] = "invalid"
        with self.assertRaises(ValueError):
            hmi.locked_reference_pages({"reference_import": ref}, ["home", "settings"])

    def test_retained_native_wallpaper_does_not_resize(self):
        import json
        from PIL import Image
        from validate_hmi import lock_background, read_wallpaper_lock
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "approved-wallpaper.png"
            Image.new("RGB", (799, 480)).save(path)
            digest = hmi._sha(path)
            with self.assertRaises(ValueError):
                lock_background(path, (800, 480), "home", hmi.BIG, digest)
            record = lock_background(path, (800, 480), "home", hmi.BIG, digest,
                                     retained_native_size=(799, 480))
            lock = Path(folder) / "wallpaper.json"
            lock.write_text(json.dumps(record))
            self.assertEqual(read_wallpaper_lock(lock)[1]["retained_native_size"], [799, 480])
            Image.new("RGB", (800, 480)).save(path)
            with self.assertRaises(ValueError):
                read_wallpaper_lock(lock)

    def test_locked_multi_page_scope_and_visual_guard(self):
        import json
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder)
            src = dest / "source"
            src.mkdir()
            (src / "app.toml").write_text('pages = ["home", "settings", "other"]')
            origin = dict(page="home")
            (dest / "origin.json").write_text(json.dumps(origin))
            for invalid in (["settings"], ["home", "missing"], ["home", "home"]):
                with self.assertRaises(ValueError):
                    hmi.validate_page_scope(dest, origin, invalid)
            hmi.lock_request_plan(dest, dict(request="Navigation", requirements=["Home"],
                                             pages=["home", "settings"]))
            self.assertEqual(hmi.request_page_scope(dest, origin), ["home", "settings"])
            a, b = dest / "a.toml", dest / "b.toml"
            a.write_text('[page]\nname="settings"\n[[component]]\nname="old"\ntype="button"\nx=1\nsendkey=2')
            b.write_text('[page]\nname="settings"\n[[component]]\nname="new"\ntype="button"\nx=1')
            hmi.verify_secondary_page_layout(a, b)
            b.write_text(b.read_text().replace("x=1", "x=2"))
            with self.assertRaisesRegex(ValueError, "Aspect"):
                hmi.verify_secondary_page_layout(a, b)

    def test_encoding_is_explicit_and_secondary_text_is_lossless(self):
        self.assertFalse(hmi.encoding_migration({}))
        self.assertTrue(hmi.encoding_migration({"encoding_migration": {"from": "iso-8859-15", "to": "utf-8"}}))
        with self.assertRaises(ValueError):
            hmi.encoding_migration({"encoding_migration": {"from": "utf-8", "to": "iso-8859-15"}})
        with tempfile.TemporaryDirectory() as folder:
            a, b = Path(folder) / "a.toml", Path(folder) / "b.toml"
            old = '[page]\nname="home"\n[[component]]\nname="t"\ntype="text"\nx=1\ntxt="RÃ©glages"'
            a.write_text(old, encoding="utf-8")
            b.write_text(old.replace("RÃ©glages", "Réglages"), encoding="utf-8")
            with self.assertRaises(ValueError):
                hmi.verify_secondary_page_layout(a, b)
            hmi.verify_secondary_page_layout(a, b, utf8_migration=True)
            for text in (old.replace("RÃ©glages", "Autre"), old.replace("RÃ©glages", "Réglages").replace("x=1", "x=2")):
                b.write_text(text, encoding="utf-8")
                with self.assertRaises(ValueError):
                    hmi.verify_secondary_page_layout(a, b, utf8_migration=True)

    def test_native_delta_detects_unrelated_properties(self):
        self.assertEqual(hmi.native_delta({"button": {"y": 2, "x": 1}},
                                         {"button": {"y": 0, "x": 3}}),
                         {("button", "y"), ("button", "x")})


    def test_creation_request_baseline_is_bound_to_origin(self):
        import json
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder)
            origin = dest / "origin.json"
            origin.write_text(json.dumps(dict(create_hmi=True, page="home")))
            hmi.lock_request_plan(dest, dict(request="New HMI", requirements=["Home"]))
            saved = json.loads((dest / "request-plan.json").read_text())
            self.assertEqual(saved["baseline"], hmi.request_baseline(dest))
            origin.write_text(json.dumps(dict(create_hmi=True, page="other")))
            self.assertNotEqual(saved["baseline"], hmi.request_baseline(dest))

    def test_request_contract_rejects_unexpected_changes(self):
        import json
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder)
            baseline = dest / "source"
            design = dest / "design"
            baseline.mkdir()
            (baseline / "app.toml").write_text("value = 1\nother = 3")
            checks = [dict(file="app.toml", path=["value"], equals=2),
                      dict(file="app.toml", path=["other"], equals=4)]
            hmi.lock_request_plan(dest, dict(request="Change app", requirements=["Change app", "Change other"], checks=checks))
            design.mkdir()
            (design / "app.toml").write_text("value = 2\nother = 4")
            contract = dict(request="Change app", baseline=hmi.source_fingerprints(baseline), plan_sha256=hmi._sha(dest / "request-plan.json"),
                            requirements=[dict(description=description, files=hmi.source_fingerprints(design), checks=[check])
                                          for description, check in zip(("Change app", "Change other"), checks)])
            (dest / "request-contract.json").write_text(json.dumps(contract))
            with self.assertRaisesRegex(ValueError, "Empreinte de conception manquante"):
                hmi.verify_request_contract(dest, design, {})
            receipt = dest / "design-request.sha256"
            receipt.write_text("invalid")
            with self.assertRaisesRegex(ValueError, "Demande modifiée"):
                hmi.verify_request_contract(dest, design, {})
            receipt.write_text(hmi._sha(dest / "request-plan.json"))
            self.assertTrue(hmi.verify_request_contract(dest, design, {}))
            (design / "unexpected.txt").write_text("unexpected")
            with self.assertRaisesRegex(ValueError, "hors contrat"):
                hmi.verify_request_contract(dest, design, {})


    def test_request_uncertainty_requires_exact_owner_decision(self):
        import json
        with tempfile.TemporaryDirectory() as folder:
            dest = Path(folder)
            source = dest / "design"
            source.mkdir()
            (source / "app.toml").write_text("pages = []")
            review = {"request_conformity": {"uncertainties": ["Position incertaine"]}}
            with self.assertRaisesRegex(ValueError, "Validation utilisateur"):
                hmi.check_request_conformity(dest, source, review)
            pending = json.loads((dest / "request-uncertainty.json").read_text())
            with self.assertRaises(ValueError):
                hmi.check_request_conformity(dest, source, {})
            review["request_conformity"]["owner_decision"] = dict(
                approved=True, evidence_sha256=pending["evidence_sha256"], decision="Accord explicite")
            self.assertIsNotNone(hmi.check_request_conformity(dest, source, review))
            (source / "app.toml").write_text("pages = ['changed']")
            with self.assertRaisesRegex(ValueError, "Validation utilisateur"):
                hmi.check_request_conformity(dest, source, review)


    def test_canonical_master_native(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            master = hmi.tracking.hmi_path(root, hmi.BIG)
            master.parent.mkdir(parents=True)
            master.write_bytes(b"native HMI")
            with mock.patch.object(hmi, "ROOT", root):
                self.assertEqual(hmi.manufacturing_master(hmi.BIG), master)
                self.assertEqual(master.read_bytes(), b"native HMI")

    def test_runtime_cache_and_automatic_approval_require_exact_evidence(self):
        import json
        from PIL import Image
        with tempfile.TemporaryDirectory() as folder:
            stage = Path(folder)
            model = hmi.SMALL
            master = stage / hmi._asset_name(model, "HMI")
            master.write_bytes(b"HMI fixture")
            extracted = stage / "extracted"
            extracted.mkdir()
            (extracted / "app.toml").write_text("pages = []")
            wallpaper = stage / "approved-wallpaper.png"
            Image.new("RGB", (480, 320)).save(wallpaper)
            (stage / "wallpaper.json").write_text(json.dumps(dict(
                status="owner-approved", page="home", model=model, sha256=hmi._sha(wallpaper))))
            preview = stage / "previews" / "home.png"
            preview.parent.mkdir()
            Image.new("RGB", (480, 320)).save(preview)
            receipt = dict(model=model, page="home", wallpaper_sha256=hmi._sha(wallpaper),
                           extracted_files=hmi.source_fingerprints(extracted),
                           artifacts={p.relative_to(stage).as_posix(): dict(
                               sha256=hmi._sha(p), size=p.stat().st_size) for p in (master, preview)})
            (stage / "design-review.json").write_text(json.dumps({"request_conformity": None}))
            (stage / "fabrication.json").write_text(json.dumps(receipt))
            scenario = stage / "test.json"
            scenario.write_text(json.dumps(dict(model=model, page="home", cases=[dict(name="off")])))
            def simulate(*args, **kwargs):
                output = args[4]
                output.mkdir()
                Image.new("RGB", (480, 320)).save(output / "off.png")
                (output / "runtime-report.json").write_text(json.dumps(dict(
                    model=model, page="home", status="RUNTIME_SCENARIOS_PASSED",
                    scenario_sha256=hmi._sha(Path(args[-1])), captures={"off": hmi._sha(output / "off.png")})))
            with mock.patch.object(hmi, "fabrication_cache_key", return_value="environment"), \
                 mock.patch.object(hmi.legacy, "nxwright_path", return_value=Path("nxwright")), \
                 mock.patch.object(hmi, "run", side_effect=simulate) as invoked:
                hmi.runtime_stage(stage, scenario)
                hmi.runtime_stage(stage, scenario)
                hmi.runtime_stage(stage, None)
                from hmi_process_support import stage_status
                self.assertEqual(stage_status(stage)["status"], "FABRICATION_VERIFIED")
                self.assertEqual(invoked.call_count, 1)
                review = stage / "review.json"
                visual = dict(fabrication_sha256=hmi._sha(stage / "fabrication.json"),
                              wallpaper_sha256=hmi._sha(wallpaper), runtime_files=hmi.runtime_evidence(stage),
                              previews={"previews/home.png": hmi._sha(preview)},
                              reviewer="unit test", notes="synthetic fixture only",
                              visual_comparison_passed=False, runtime_review_passed=True)
                review.write_text(json.dumps(visual))
                with self.assertRaises(ValueError):
                    hmi.automatic_approval(stage, review)
                visual["visual_comparison_passed"] = True
                review.write_text(json.dumps(visual))
                self.assertTrue(hmi.automatic_approval(stage, review).is_file())
                (stage / "design-review.json").write_text(json.dumps({"request_conformity": {"uncertainties": ["visual"]}}))
                with self.assertRaisesRegex(ValueError, "Accord utilisateur explicite"):
                    hmi.automatic_approval(stage, review)
                import hashlib
                expected = {key: visual[key] for key in ("fabrication_sha256", "runtime_files", "wallpaper_sha256", "previews")}
                visual["owner_decision"] = dict(approved=True, decision="Synthetic fixture only",
                    evidence_sha256=hashlib.sha256(json.dumps(expected, sort_keys=True, ensure_ascii=False).encode()).hexdigest())
                review.write_text(json.dumps(visual))
                self.assertTrue(hmi.automatic_approval(stage, review).is_file())
                from nextion_git_publish import verify_owner_approval, PublicationError
                approval = json.loads((stage / "approval.json").read_text())
                verify_owner_approval(stage, approval)
                downgraded = dict(approval, owner_approval="Autorisation permanente")
                with self.assertRaises(PublicationError):
                    verify_owner_approval(stage, downgraded)
                capture = stage / "runtime-validation/off.png"
                capture.write_bytes(b"tampered")
                with self.assertRaises(PublicationError):
                    verify_owner_approval(stage, approval)
                with self.assertRaises(ValueError):
                    hmi.automatic_approval(stage, review)
                hmi.runtime_stage(stage, scenario)
                self.assertEqual(invoked.call_count, 2)

    def test_missing_page_choices(self):
        for answers, expected in ((["c", "home"], ("home", False)),
                                  (["n"], ("newPage", True))):
            with mock.patch("builtins.input", side_effect=answers):
                self.assertEqual(hmi.select_page(["home"], "newPage"), expected)
        with mock.patch("builtins.input", side_effect=["a"]):
            with self.assertRaisesRegex(ValueError, "annulée"):
                hmi.select_page(["home"], "missing")
        with mock.patch("builtins.input", side_effect=AssertionError("unexpected question")):
            self.assertEqual(hmi.select_page(["home"], "home"), ("home", False))

    def test_missing_hmi_creation_plan(self):
        with tempfile.TemporaryDirectory() as folder:
            with mock.patch.object(hmi, "EDIT_ROOT", Path(folder)), \
                 mock.patch("builtins.input", side_effect=["8.0.0"]):
                hmi.prepare_creation(hmi.SMALL, "new.HMI", "home")
                self.assertTrue((Path(folder) / "new/new.HMI/origin.json").is_file())
                self.assertFalse(any(Path(folder).rglob("*.tft")))

    def test_master_selection_interactive_paths(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            masters = {m: root / (m + ".HMI") for m in hmi.MODEL_SET}
            for p in masters.values():
                p.write_bytes(b"native master")
            name = masters[hmi.SMALL].name
            with mock.patch.object(hmi, "ROOT", root), \
                 mock.patch.object(hmi.tracking, "hmi_path", side_effect=lambda root, model: masters[model]):
                for answers, supplied, expected in (
                    ([name], None, (hmi.SMALL, name, False)),
                    (["c", name], "missing.HMI", (hmi.SMALL, name, False)),
                    (["n"], "new.HMI", (None, "new.HMI", True)),
                ):
                    with self.subTest(answers=answers), mock.patch("builtins.input", side_effect=answers):
                        self.assertEqual(hmi.select_master(hmi=supplied), expected)
                with mock.patch("builtins.input", side_effect=AssertionError("unexpected question")):
                    self.assertEqual(hmi.select_master(hmi=name), (hmi.SMALL, name, False))
                with mock.patch("builtins.input", return_value="a"):
                    with self.assertRaisesRegex(ValueError, "annulée"):
                        hmi.select_master(hmi="missing.HMI")
                masters[hmi.SMALL].unlink()
                with mock.patch("builtins.input", return_value="a"):
                    with self.assertRaisesRegex(ValueError, "annulée"):
                        hmi.select_master(hmi=name)

    def test_prepare_existing_and_new_page(self):
        import json
        for model, size in ((hmi.SMALL, (480, 320)), (hmi.BIG, (800, 480))):
            for requested, answers, expected, creation in (
                (None, ["home"], "home", False),
                ("home", [], "home", False),
                ("missing", ["c", "home"], "home", False),
                ("newPage", ["n"], "newPage", True),
            ):
                with self.subTest(model=model, requested=requested), tempfile.TemporaryDirectory() as folder:
                    root = Path(folder)
                    master = root / (model + ".HMI")
                    master.write_bytes(b"immutable master")
                    def extract(src, dest, *args):
                        pages = dest / "pages"
                        pages.mkdir(parents=True)
                        (dest / "app.toml").write_text('name = "Flowio-7.0.0"\nscreen = "' + model + '"\npages = ["home", "other"]\n')
                        (pages / "home.page.toml").write_text('[page]\nname = "home"\nw = %d\nh = %d\n' % size)
                        (pages / "home.nx").write_text("")
                    with mock.patch.object(hmi, "ROOT", root), mock.patch.object(hmi, "EDIT_ROOT", root / "edit"), mock.patch.object(hmi.tracking, "hmi_path", return_value=master), mock.patch.object(hmi, "select_master", return_value=(model, master.name, False)), mock.patch.object(hmi.legacy, "nxwright_path", return_value=Path("nxwright")), mock.patch("extract_hmi_cached.extract", side_effect=extract), mock.patch("builtins.input", side_effect=answers):
                        hmi.prepare(hmi=master.name, page=requested)
                    dest = root / "edit" / model
                    meta = json.loads((dest / "origin.json").read_text())
                    report = json.loads((dest / "inventory.json").read_text())
                    self.assertEqual(meta["page"], expected)
                    self.assertEqual(meta["create_page"], creation)
                    self.assertEqual(meta["page_index"], 2 if creation else 0)
                    self.assertEqual(report["resolution"], list(size))
                    self.assertEqual(report["selected_pages"], [expected])
                    self.assertEqual(master.read_bytes(), b"immutable master")

    def test_platformio_no_publish_uses_existing_cli(self):
        targets = {}
        project = Path(__file__).resolve().parents[2]

        class FakeEnv:
            def subst(self, value):
                return str(project)

            def AddCustomTarget(self, **kwargs):
                targets[kwargs["name"]] = kwargs["actions"]

        runpy.run_path(str(Path(__file__).with_name("pio_nextion_targets.py")),
                       init_globals={"Import": lambda _: None, "env": FakeEnv()})
        with mock.patch("subprocess.run", return_value=mock.Mock(returncode=0)) as run:
            self.assertEqual(targets["no-publish"](None, None, None), 0)
            run.assert_called_once_with(
                [sys.executable, str(project / "nextion/scripts/hmi_reference.py"),
                 "compile", "--no-publish"], cwd=str(project), check=False)
        with mock.patch("subprocess.run", return_value=mock.Mock(returncode=7)):
            self.assertEqual(targets["no-publish"](None, None, None), 7)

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

    def test_checkout_newlines_and_macos_unicode_paths_preserve_hmi_receipt(self):
        # Exercise both HMI families, with actual Git-for-Windows CRLF
        # conversion and the macOS-style path used by our CI publisher tests.
        for model in hmi.MODEL_SET:
            with self.subTest(model=model), tempfile.TemporaryDirectory() as folder:
                root = (Path(folder) / "Users" / "developer" / "Library"
                        / "Application Support" / "Études Nextion" / "Flow.io-Waveshare")
                source = hmi.tracking.source_path(root, model)
                pages = source / "pages"
                pages.mkdir(parents=True)
                app = source / "app.toml"
                script = pages / "pageHome.nx"
                app.write_bytes(b'name = "Flowio"\nencoding = "iso-8859-15"\n')
                script.write_bytes(b'on page.load:\n  t0.txt="Ready"\n')
                binary_font = source / "fonts" / "font.zi"
                binary_font.parent.mkdir()
                binary_font.write_bytes(b"native\r\nfont\x00")
                renderers = root / "nextion" / "scripts"
                renderers.mkdir(parents=True)
                generators = (hmi.tracking.SMALL_GENERATORS
                              if model == hmi.SMALL else
                              hmi.tracking.LARGE_GENERATORS)
                for name in generators:
                    (renderers / name).write_bytes(b"# renderer\nvalue = 1\n")
                assets = root / "nextion" / "assets"
                assets.mkdir(parents=True)
                image = assets / "pump.png"
                image.write_bytes(b"image\r\nbytes\x00")
                official_hmi = hmi.tracking.hmi_path(root, model)
                official_hmi.parent.mkdir(parents=True, exist_ok=True)
                official_hmi.write_bytes(b"official, immutable HMI binary")
                original = hmi.tracking.fingerprint(root, model)
                hmi.tracking.write(root, model)
                self.assertEqual(hmi.tracking.classify(root, model), "clean")

                for path in (app, script, renderers / generators[0]):
                    path.write_bytes(path.read_bytes().replace(b"\n", b"\r\n"))
                self.assertEqual(hmi.tracking.fingerprint(root, model), original)
                self.assertEqual(hmi.tracking.classify(root, model), "clean")

                # A genuine edit is still detected (not masked by newline
                # canonicalization), and binary resources must be exact.
                script.write_bytes(script.read_bytes() + b'  t0.txt="Changed"\r\n')
                self.assertEqual(hmi.tracking.classify(root, model), "source")
                script.write_bytes(b'on page.load:\r\n  t0.txt="Ready"\r\n')
                self.assertEqual(hmi.tracking.classify(root, model), "clean")
                image.write_bytes(image.read_bytes() + b"\x01")
                self.assertEqual(hmi.tracking.classify(root, model), "source")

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
