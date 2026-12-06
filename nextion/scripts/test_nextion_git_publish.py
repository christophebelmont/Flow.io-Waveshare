#!/usr/bin/env python3
"""Real local Git push/commit regression tests; no GitHub credentials needed.

These tests create a throwaway bare Git repository. The production guard
accepts GitHub Flow.io repositories and is patched for the local remote.
"""
from pathlib import Path
import hashlib
import json
import subprocess
import tempfile
import unittest
from unittest import mock

import auto_nextion_sync as tracking
import nextion_git_publish as pub


def git(root: Path, *args: str) -> str:
    result = subprocess.run(
        ["git", "-C", str(root), *args],
        check=True, text=True, capture_output=True)
    return result.stdout.strip()


class GitHubPublicationTests(unittest.TestCase):
    def test_derived_files_follow_canonical_master(self):
        for model in tracking.MODELS:
            master = tracking.hmi_path(self.root, model)
            derived = master.with_suffix("")
            self.assertEqual(tracking.source_path(self.root, model), derived / "source")
            self.assertEqual(tracking.receipt_path(self.root, model), derived / "editor-sync.json")
            self.assertEqual(pub.update_replace_dirs(self.root, {"model": model, "page": "pageHomeAnim"}),
                             [(derived / "source").relative_to(self.root).as_posix(),
                              (derived / "validation/pageHomeAnim").relative_to(self.root).as_posix()])

    def test_native_candidate_transport_exact_plan(self):
        from hmi_build_cache import inventory
        package = self.base / "package"
        target = package / "nextion/releases/7.0.0/native.HMI"
        target.parent.mkdir(parents=True)
        target.write_bytes(b"native candidate fixture")
        base = git(self.root, "rev-parse", "HEAD")
        files = inventory(package, [target])
        blobs, transfer = pub.differential_transfer(self.root, package, files, base)
        plan = dict(base_commit=base, files=files, git_blobs=blobs, transfer=transfer)
        (package.parent / (package.name + ".publication-plan.json")).write_text(json.dumps(plan))
        with mock.patch.object(pub, "_github_origin", return_value=True), \
             mock.patch.object(pub, "verified_publication_plan", return_value=plan), \
             mock.patch.object(pub, "_is_ci", return_value=False):
            result = pub.publish_update(self.root, self.base / "stage", package, "dev")
        self.assertEqual(result["status"], "UPDATE_PUBLICATION_CONFIRMED")
        self.assertEqual(git(self.root, "show", result["commit"] + ":nextion/releases/7.0.0/native.HMI"),
                         "native candidate fixture")
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), base)

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.root = self.base / getattr(self, "repository_relative_path",
                                        "Flow.io-Waveshare")
        self.root.mkdir(parents=True)
        # Real RemoteDisplay branch ignores all binary outputs by default.
        (self.root / ".gitignore").write_text("binary/\n.pio/\n", encoding="utf-8")
        self.remote = self.base / "origin.git"
        subprocess.run(["git", "init", "--bare", str(self.remote)], check=True,
                       capture_output=True)
        git(self.root, "init")
        git(self.root, "checkout", "-b", "dev")
        git(self.root, "config", "user.name", "HMI CI")
        git(self.root, "config", "user.email", "hmi-ci@example.invalid")

        scripts = self.root / "nextion/scripts"
        scripts.mkdir(parents=True)
        for name in set(tracking.SMALL_GENERATORS + tracking.LARGE_GENERATORS):
            (scripts / name).write_text("# renderer source\n", encoding="utf-8")
        for model in pub.HMI_MODELS:
            source = tracking.source_path(self.root, model)
            source.mkdir(parents=True)
            (source / "app.toml").write_text('name = "Flowio"\n', encoding="utf-8")
            hmi = tracking.hmi_path(self.root, model)
            hmi.parent.mkdir(parents=True, exist_ok=True)
            hmi.write_bytes(b"VALIDATED-HMI" * 1000)
            tracking.write(self.root, model)
        self._write_tfts(b"VALIDATED-TFT" * 1200)
        unrelated = self.root / "src"
        unrelated.mkdir()
        (unrelated / "firmware.cpp").write_text("// original firmware\n", encoding="utf-8")
        git(self.root, "add", "-A")
        # A fresh git clone ships a versioned initial manifest. Rebuilds
        # refresh it locally without committing its changing SHA-256 hashes.
        git(self.root, "add", "-f", "--", "binary/manifest.json")
        git(self.root, "commit", "-m", "initial baseline")
        git(self.root, "remote", "add", "origin", str(self.remote))
        git(self.root, "push", "-u", "origin", "dev")
        self.real_github_origin = pub._github_origin
        self.real_can_publish = pub._can_publish
        self.patches = [
            mock.patch.object(pub, "_is_ci", return_value=False),
            mock.patch.object(pub, "_github_origin", return_value=True),
            mock.patch.object(pub, "_can_publish", return_value=True),
        ]
        for p in self.patches:
            p.start()

    def tearDown(self):
        for p in reversed(self.patches):
            p.stop()
        self.temp.cleanup()

    def _write_tfts(self, data: bytes) -> None:
        entries = []
        for model in pub.MODELS:
            name = f"FlowIO_Nextion_{model}-7.0.0.tft"
            for rel in (f"nextion/releases/7.0.0/{name}", f"binary/{name}"):
                path = self.root / rel
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data + model.encode("ascii"))
            full = self.root / "binary" / name
            entries.append({
                "version": "7.0.0", "display_compatibility": model,
                "path": name, "size": full.stat().st_size,
                "sha256": hashlib.sha256(full.read_bytes()).hexdigest(),
            })
        (self.root / "binary/manifest.json").write_text(
            json.dumps({"artifacts": {"nextion": entries}}), encoding="utf-8")

    def _change_checked_files(self) -> None:
        model = pub.HMI_MODELS[0]
        hmi = tracking.hmi_path(self.root, model)
        hmi.write_bytes(hmi.read_bytes() + b"EDITOR_CHANGE")
        source = tracking.source_path(self.root, model) / "pages"
        source.mkdir(exist_ok=True)
        (source / "pageHome.nx").write_text("on pageHome.load:\n", encoding="utf-8")
        tracking.write(self.root, model)
        self._write_tfts(b"NEW-NATIVE-TFT" * 1000)

    def test_read_only_clone_preserves_worktree_and_index(self):
        self._change_checked_files()
        firmware = self.root / "src/firmware.cpp"
        firmware.write_text("// staged unrelated change\\n", encoding="utf-8")
        git(self.root, "add", "src/firmware.cpp")
        head = git(self.root, "rev-parse", "HEAD")
        staged = git(self.root, "diff", "--cached", "--name-only")
        state = git(self.root, "status", "--porcelain", "--untracked-files=all")
        with mock.patch.object(pub, "_can_publish", return_value=False) as probe:
            with mock.patch.object(pub, "_git", wraps=pub._git) as calls:
                self.assertIsNone(pub.publish(self.root))
                self.assertFalse(any(call.args[1] in ("add", "commit", "push")
                                     for call in calls.call_args_list))
            probe.assert_called_once()
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)
        self.assertEqual(git(self.root, "diff", "--cached", "--name-only"), staged)
        self.assertEqual(git(self.root, "status", "--porcelain", "--untracked-files=all"), state)

    def test_clean_clone_never_probes_network(self):
        # The baseline has ignored binary release copies, but no tracked changes.
        # Publish once, then ensure the next no-op needs no permission check.
        pub.publish(self.root)
        with mock.patch.object(pub, "_can_publish", side_effect=AssertionError("network probe")):
            self.assertIsNone(pub.publish(self.root))

    def test_pending_local_commit_read_only_is_not_rewritten(self):
        self._change_checked_files()
        paths = pub._artifact_paths("7.0.0")
        git(self.root, "add", "-A", "--", *[x for x in paths if not x.startswith("binary/")])
        git(self.root, "commit", "-m", "local HMI work")
        head = git(self.root, "rev-parse", "HEAD")
        remote = git(self.root, "rev-parse", "origin/dev")
        with mock.patch.object(pub, "_can_publish", return_value=False):
            self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)
        self.assertEqual(git(self.root, "rev-parse", "origin/dev"), remote)

    def test_preflight_is_noninteractive_and_never_creates_remote_ref(self):
        with mock.patch.object(pub, "_can_publish", side_effect=self.real_can_publish):
            self.assertTrue(pub._can_publish(self.root, "dev"))
        self.assertFalse(git(self.root, "ls-remote", "--heads", "origin",
                            "flowio-nextion-write-check-*"))

    def test_failed_preflight_is_a_read_only_skip(self):
        self._change_checked_files()
        before = git(self.root, "rev-parse", "HEAD")
        denied = subprocess.CompletedProcess(args=["git"], returncode=128,
                                            stdout="", stderr="Authentication failed")
        with mock.patch.object(pub, "_can_publish", side_effect=self.real_can_publish):
            with mock.patch.object(pub.subprocess, "run", return_value=denied) as run:
                with mock.patch.object(pub, "_git", return_value="abcdef123456"):
                    self.assertFalse(pub._can_publish(self.root, "dev"))
                cmd = run.call_args.args[0]
                self.assertIn("--dry-run", cmd)
                self.assertIn("--porcelain", cmd)
                self.assertIn("HEAD:refs/heads/flowio-nextion-write-check-abcdef123456", cmd)
                self.assertEqual(run.call_args.kwargs["env"]["GIT_TERMINAL_PROMPT"], "0")
                self.assertEqual(run.call_args.kwargs["env"]["GCM_INTERACTIVE"], "never")
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), before)

    def test_preflight_timeout_does_not_block_local_build(self):
        self._change_checked_files()
        with mock.patch.object(pub, "_can_publish", side_effect=self.real_can_publish):
            with mock.patch.object(pub, "_git", return_value="abcdef123456"):
                with mock.patch.object(pub.subprocess, "run",
                                       side_effect=subprocess.TimeoutExpired("git", 15)):
                    self.assertFalse(pub._can_publish(self.root, "dev"))

    def test_esp32_only_manifest_update_never_creates_nextion_commit(self):
        pub.publish(self.root)
        prior_head = git(self.root, "rev-parse", "HEAD")
        manifest = self.root / "binary/manifest.json"
        payload = json.loads(manifest.read_text(encoding="utf-8"))
        payload["generated_at"] = "2026-12-01T10:00:00+00:00"
        payload["artifacts"]["flowios3"] = [{
            "path": "flowios3-2026.11.1.bin", "sha256": "new-esp32-hash",
            "build_date": "2026-12-01T10:00:00+00:00",
        }]
        manifest.write_text(json.dumps(payload), encoding="utf-8")
        with mock.patch.object(pub, "_can_publish",
                               side_effect=AssertionError("unexpected network probe")):
            self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), prior_head)
        self.assertIn("binary/manifest.json", git(
            self.root, "status", "--short", "--", "binary/manifest.json"))

    def test_esp32_only_pending_commit_is_never_republished(self):
        pub.publish(self.root)
        remote_head = git(self.root, "rev-parse", "origin/dev")
        manifest = self.root / "binary/manifest.json"
        payload = json.loads(manifest.read_text(encoding="utf-8"))
        payload["artifacts"]["spiffs"] = [{
            "path": "flowios3-spiffs-2026.11.1.bin",
            "sha256": "changed-local-spiffs",
        }]
        manifest.write_text(json.dumps(payload), encoding="utf-8")
        git(self.root, "add", "-f", "--", "binary/manifest.json")
        git(self.root, "commit", "-m", "local ESP32 manifest only")
        local_head = git(self.root, "rev-parse", "HEAD")
        with mock.patch.object(pub, "_can_publish",
                               side_effect=AssertionError("unexpected network probe")):
            self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), local_head)
        self.assertEqual(git(self.root, "rev-parse", "origin/dev"), remote_head)

    def test_nextion_manifest_date_only_does_not_trigger_commit(self):
        pub.publish(self.root)
        head = git(self.root, "rev-parse", "HEAD")
        manifest = self.root / "binary/manifest.json"
        payload = json.loads(manifest.read_text(encoding="utf-8"))
        payload["generated_at"] = "2026-12-01T11:00:00+00:00"
        payload["artifacts"]["nextion"][0]["build_date"] = "2026-12-01T11:00:00+00:00"
        manifest.write_text(json.dumps(payload), encoding="utf-8")
        with mock.patch.object(pub, "_can_publish",
                               side_effect=AssertionError("unexpected network probe")):
            self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)

    def test_nextion_manifest_hash_change_does_not_trigger_git_commit(self):
        pub.publish(self.root)
        manifest = self.root / "binary/manifest.json"
        payload = json.loads(manifest.read_text(encoding="utf-8"))
        payload["artifacts"]["nextion"][0]["sha256"] = "different-nextion"
        manifest.write_text(json.dumps(payload), encoding="utf-8")
        self.assertFalse(pub._unpublished_nextion_changes(
            self.root, "dev", pub._artifact_paths("7.0.0"), "7.0.0"))

    def test_remote_only_nextion_commit_does_not_trigger_a_push(self):
        pub.publish(self.root)
        remote_clone = self.base / "remote-writer"
        git(self.base, "clone", "--branch", "dev", str(self.remote), str(remote_clone))
        git(remote_clone, "config", "user.name", "Remote writer")
        git(remote_clone, "config", "user.email", "remote@example.invalid")
        hmi = tracking.hmi_path(remote_clone, pub.HMI_MODELS[0])
        hmi.write_bytes(hmi.read_bytes() + b"REMOTE_ONLY")
        git(remote_clone, "add", "-A")
        git(remote_clone, "commit", "-m", "remote Nextion HMI update")
        git(remote_clone, "push", "origin", "dev")
        git(self.root, "fetch", "origin", "dev")
        local_head = git(self.root, "rev-parse", "HEAD")
        with mock.patch.object(pub, "_can_publish",
                               side_effect=AssertionError("unexpected network probe")):
            self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), local_head)

    def test_remote_only_manifest_change_does_not_trigger_a_push(self):
        pub.publish(self.root)
        remote_clone = self.base / "remote-writer"
        git(self.base, "clone", "--branch", "dev", str(self.remote), str(remote_clone))
        git(remote_clone, "config", "user.name", "Remote writer")
        git(remote_clone, "config", "user.email", "remote@example.invalid")
        manifest = remote_clone / "binary/manifest.json"
        payload = json.loads(manifest.read_text(encoding="utf-8"))
        payload["artifacts"]["nextion"][0]["sha256"] = "remote-only-hash"
        manifest.write_text(json.dumps(payload), encoding="utf-8")
        git(remote_clone, "add", "-f", "binary/manifest.json")
        git(remote_clone, "commit", "-m", "remote-only Nextion manifest update")
        git(remote_clone, "push", "origin", "dev")
        git(self.root, "fetch", "origin", "dev")
        with mock.patch.object(pub, "_can_publish",
                               side_effect=AssertionError("unexpected network probe")):
            self.assertIsNone(pub.publish(self.root))

    def test_stress_300_irrelevant_manifest_rewrites(self):
        import copy
        import random

        pub.publish(self.root)
        source = self.root / "binary/manifest.json"
        original = json.loads(source.read_text(encoding="utf-8"))
        baseline = git(self.root, "rev-parse", "HEAD")
        rng = random.Random(20261201)
        paths = pub._artifact_paths("7.0.0")
        for i in range(300):
            changed = copy.deepcopy(original)
            changed["generated_at"] = "2026-12-01T%02d:%02d:00+00:00" % (i % 24, i % 60)
            changed["release"] = "2026.%02d.%02d" % (1 + i % 12, 1 + i % 28)
            changed["artifacts"]["flowios3"] = [{
                "path": "flowios3-2026.11.1.bin", "sha256": str(rng.getrandbits(256)),
                "build_date": str(i),
            }]
            changed["artifacts"]["spiffs"] = [{
                "path": "flowios3-spiffs-2026.11.1.bin",
                "sha256": str(rng.getrandbits(256)),
            }]
            changed["artifacts"]["nextion"][0]["build_date"] = str(i)
            changed["artifacts"]["nextion"].append({
                "version": "6.0.0", "sha256": str(rng.getrandbits(128)),
            })
            rng.shuffle(changed["artifacts"]["nextion"])
            source.write_text(json.dumps(changed), encoding="utf-8")
            with self.subTest(case=i):
                self.assertFalse(pub._unpublished_nextion_changes(
                    self.root, "dev", paths, "7.0.0"))
        with mock.patch.object(pub, "_can_publish",
                               side_effect=AssertionError("unexpected network probe")):
            self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), baseline)

    def test_hmi_edit_does_not_accidentally_publish_esp32_manifest(self):
        pub.publish(self.root)
        remote_manifest = git(self.root, "show", "origin/dev:binary/manifest.json")
        hmi = tracking.hmi_path(self.root, pub.HMI_MODELS[0])
        hmi.write_bytes(hmi.read_bytes() + b"VALID_EDITOR_CHANGE")
        tracking.write(self.root, pub.HMI_MODELS[0])
        local_manifest = self.root / "binary/manifest.json"
        payload = json.loads(local_manifest.read_text(encoding="utf-8"))
        payload["artifacts"]["flowios3"] = [{
            "path": "flowios3-2026.11.1.bin", "sha256": "another-esp32-hash",
        }]
        local_manifest.write_text(json.dumps(payload), encoding="utf-8")
        self.assertTrue(pub.publish(self.root))
        files = git(self.root, "show", "--format=", "--name-only", "HEAD")
        self.assertNotIn("binary/manifest.json", files)
        self.assertIn("FlowIO_Nextion_", files)
        self.assertEqual(git(self.root, "show", "origin/dev:binary/manifest.json"),
                         remote_manifest)
        self.assertIn("binary/manifest.json", git(
            self.root, "status", "--short", "--", "binary/manifest.json"))
        # The second run must not publish the ESP32-only manifest change.
        with mock.patch.object(pub, "_can_publish",
                               side_effect=AssertionError("unexpected network probe")):
            self.assertIsNone(pub.publish(self.root))

    def test_mixed_live_manifest_still_publishes_only_nextion_files(self):
        pub.publish(self.root)
        self._change_checked_files()
        manifest = self.root / "binary/manifest.json"
        payload = json.loads(manifest.read_text(encoding="utf-8"))
        payload["artifacts"]["flowios3"] = [{
            "path": "flowios3-2026.11.1.bin",
            "sha256": "unpublished-esp32-hash",
        }]
        manifest.write_text(json.dumps(payload), encoding="utf-8")
        self.assertTrue(pub.publish(self.root))
        committed = git(self.root, "show", "--format=", "--name-only", "HEAD")
        self.assertNotIn("binary/manifest.json", committed)
        self.assertIn("FlowIO_Nextion_", committed)
        self.assertIn("binary/manifest.json", git(
            self.root, "status", "--short", "--", "binary/manifest.json"))


    def test_only_checked_nextion_files_are_pushed(self):
        self._change_checked_files()
        firmware = self.root / "src/firmware.cpp"
        firmware.write_text("// staged but unrelated\n", encoding="utf-8")
        git(self.root, "add", "src/firmware.cpp")
        published = pub.publish(self.root)
        self.assertTrue(published)
        files = git(self.root, "show", "--format=", "--name-only", "HEAD").splitlines()
        self.assertTrue(any(x.endswith(".HMI") for x in files))
        self.assertTrue(any(x.endswith(".tft") for x in files))
        self.assertTrue(any(x.endswith("pageHome.nx") for x in files))
        self.assertTrue(any(x.endswith("editor-sync.json") for x in files))
        self.assertNotIn("src/firmware.cpp", files)
        self.assertNotIn("binary/manifest.json", files)
        for model in pub.MODELS:
            self.assertIn(f"nextion/releases/7.0.0/FlowIO_Nextion_{model}-7.0.0.tft", files)
            self.assertNotIn(f"binary/FlowIO_Nextion_{model}-7.0.0.tft", files)
        self.assertEqual(git(self.root, "rev-parse", "origin/dev"),
                         git(self.root, "rev-parse", "HEAD"))
        self.assertEqual(git(self.root, "diff", "--cached", "--name-only"),
                         "src/firmware.cpp")

    def test_noop_does_not_create_commit_or_contact_remote(self):
        self._change_checked_files()
        pub.publish(self.root)
        head = git(self.root, "rev-parse", "HEAD")
        with mock.patch.object(pub, "_git", wraps=pub._git) as call:
            self.assertIsNone(pub.publish(self.root))
            self.assertFalse(any(item.args[1] == "push" for item in call.call_args_list))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)

    def test_precommitted_nextion_update_publishes_on_cache_hit(self):
        self._change_checked_files()
        paths = pub._artifact_paths("7.0.0")
        git(self.root, "add", "-A", "--", *[x for x in paths if not x.startswith("binary/")])
        git(self.root, "commit", "-m", "manual approved HMI update")
        expected_head = git(self.root, "rev-parse", "HEAD")
        pub.publish(self.root)
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), expected_head)
        self.assertEqual(git(self.root, "rev-parse", "origin/dev"), expected_head)

    def test_unrelated_local_commit_is_not_pushed_by_cached_nextion(self):
        # The real branch ignores binary/. First publish the validated TFTs,
        # so a later cached build truly has NO unpublished Nextion artifacts.
        pub.publish(self.root)
        file = self.root / "src/firmware.cpp"
        file.write_text("// unrelated firmware change\n", encoding="utf-8")
        git(self.root, "add", "src/firmware.cpp")
        git(self.root, "commit", "-m", "firmware work in progress")
        remote_head = git(self.root, "rev-parse", "origin/dev")
        self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "origin/dev"), remote_head)

    def test_failed_push_keeps_local_commit_and_can_retry(self):
        self._change_checked_files()
        git(self.root, "remote", "set-url", "origin", str(self.base / "not-found.git"))
        with self.assertRaisesRegex(pub.PublicationError, "commit local"):
            pub.publish(self.root)
        local_head = git(self.root, "rev-parse", "HEAD")
        self.assertEqual(git(self.root, "log", "-1", "--format=%s"), pub.AUTO_SUBJECT)
        git(self.root, "remote", "set-url", "origin", str(self.remote))
        result = pub.publish(self.root)
        self.assertEqual(result, local_head[:7])
        self.assertEqual(git(self.root, "rev-parse", "origin/dev"), local_head)

    def test_remote_non_fast_forward_is_reported_without_force(self):
        # A second developer updated the branch before our automatic push.
        concurrent = self.base / "other-developer"
        git(self.base, "clone", "--branch", "dev", str(self.remote), str(concurrent))
        git(concurrent, "config", "user.name", "Other developer")
        git(concurrent, "config", "user.email", "other@example.invalid")
        (concurrent / "independent.txt").write_text("remote change\n", encoding="utf-8")
        git(concurrent, "add", "independent.txt")
        git(concurrent, "commit", "-m", "remote update")
        git(concurrent, "push", "origin", "dev")
        remote_head = git(concurrent, "rev-parse", "HEAD")

        self._change_checked_files()
        with self.assertRaisesRegex(pub.PublicationError, "branche GitHub"):
            pub.publish(self.root)
        self.assertEqual(git(self.root, "log", "-1", "--format=%s"), pub.AUTO_SUBJECT)
        self.assertEqual(git(concurrent, "rev-parse", "HEAD"), remote_head)
        self.assertNotEqual(git(self.root, "rev-parse", "HEAD"), remote_head)

    def test_verify_blocks_corrupted_tft_without_git_mutation(self):
        self._change_checked_files()
        path = self.root / "binary/FlowIO_Nextion_NX8048P070_011-7.0.0.tft"
        path.write_bytes(path.read_bytes() + b"invalid")
        head = git(self.root, "rev-parse", "HEAD")
        with self.assertRaisesRegex(pub.PublicationError, "SHA-256"):
            pub.publish(self.root)
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)

    def test_detached_head_has_actionable_diagnostic(self):
        git(self.root, "checkout", "--detach")
        self._change_checked_files()
        with self.assertRaisesRegex(pub.PublicationError, "HEAD détachée"):
            pub.publish(self.root)
        self.assertEqual(git(self.root, "log", "-1", "--format=%s"),
                         "initial baseline")

    def test_nested_directory_cannot_publish_from_parent_repository(self):
        nested = self.root / "some-other-project"
        nested.mkdir()
        with mock.patch.object(pub, "_verify", return_value=None):
            with self.assertRaisesRegex(pub.PublicationError, "dépôt Git inattendu"):
                pub.publish(nested)

    def test_wrong_origin_rejected_without_commit(self):
        self._change_checked_files()
        with mock.patch.object(pub, "_github_origin", return_value=False):
            with self.assertRaisesRegex(pub.PublicationError, "origin"):
                pub.publish(self.root)
        self.assertEqual(git(self.root, "log", "-1", "--format=%s"),
                         "initial baseline")

    def test_expected_github_origins_and_failure_messages(self):
        for owner in ("stephdust", "christophebelmont", "another-contributor"):
            for url in (
                f"git@github.com:{owner}/Flow.io-Waveshare.git",
                f"https://github.com/{owner}/Flow.io-Waveshare",
                f"ssh://git@github.com/{owner}/Flow.io-Waveshare.git",
            ):
                with self.subTest(url=url):
                    self.assertTrue(self.real_github_origin(url))
        for url in (
            "https://github.com/christophebelmont/Other-project.git",
            "https://github.com.example.org/owner/Flow.io-Waveshare.git",
            "https://github.com@other.example/owner/Flow.io-Waveshare.git",
            "https://github.com/owner/Flow.io-Waveshare/extra",
            "http://github.com/owner/Flow.io-Waveshare.git",
            str(self.remote),
        ):
            with self.subTest(url=url):
                self.assertFalse(self.real_github_origin(url))
        self.assertIn("réseau", pub._failure_hint("Could not resolve host github.com"))
        self.assertIn("Authentification", pub._failure_hint("Authentication failed"))
        self.assertIn("branche GitHub", pub._failure_hint("non-fast-forward"))
        self.assertNotIn("secret", pub._redact("https://secret@github.com/owner/repo"))

    def test_push_url_is_validated_instead_of_fetch_url(self):
        self._change_checked_files()
        git(self.root, "remote", "set-url", "origin",
            "https://github.com/christophebelmont/Flow.io-Waveshare.git")
        git(self.root, "remote", "set-url", "--push", "origin",
            "https://github.com/christophebelmont/Other-project.git")
        head = git(self.root, "rev-parse", "HEAD")
        status = git(self.root, "status", "--porcelain")
        with mock.patch.object(pub, "_github_origin", side_effect=self.real_github_origin):
            with self.assertRaisesRegex(pub.PublicationError, "URL de push"):
                pub.publish(self.root)
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)
        self.assertEqual(git(self.root, "status", "--porcelain"), status)

    def test_multiple_push_destinations_rejected_without_git_mutation(self):
        self._change_checked_files()
        git(self.root, "config", "--add", "remote.origin.pushurl", str(self.remote))
        git(self.root, "config", "--add", "remote.origin.pushurl", str(self.base / "other.git"))
        head = git(self.root, "rev-parse", "HEAD")
        status = git(self.root, "status", "--porcelain")
        with self.assertRaisesRegex(pub.PublicationError, "une seule URL"):
            pub.publish(self.root)
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)
        self.assertEqual(git(self.root, "status", "--porcelain"), status)


class MacOSPathSimulationTests(GitHubPublicationTests):
    """Repeat the real Git tests in a macOS-style path with spaces/Unicode.

    These tests run on Linux, Windows and native macOS CI. They emulate
    macOS path conventions on non-Mac hosts; only a macOS runner can prove
    the OS's native behavior.
    """
    repository_relative_path = (
        "Users/steph/Library/Application Support/"
        "Études Nextion/Flow.io-Waveshare"
    )

    def test_differential_package_and_remote_confirmation(self):
        from hmi_build_cache import inventory
        package = self.base / "package"
        package.mkdir()
        (package / "src").mkdir()
        original = self.root / "src/firmware.cpp"
        (package / "src/firmware.cpp").write_bytes(original.read_bytes())
        (package / "archive.cpp").write_bytes(original.read_bytes())
        (package / "new.txt").write_text("new unique blob")
        (package / "copy.txt").write_text("new unique blob")
        base = git(self.root, "rev-parse", "HEAD")
        files = inventory(package, sorted(p for p in package.rglob("*") if p.is_file()))
        blobs, transfer = pub.differential_transfer(self.root, package, files, base)
        self.assertEqual(len(transfer["upload_blobs"]), 1)
        self.assertEqual(len(transfer["reused_blobs"]), 1)
        self.assertEqual(transfer["unchanged_paths"], ["src/firmware.cpp"])
        self.assertEqual(transfer["upload_bytes"], len("new unique blob"))
        plan = dict(base_commit=base, files=files, git_blobs=blobs, transfer=transfer)
        (self.base / "package.publication-plan.json").write_text(json.dumps(plan))
        for name in transfer["tree_changes"]:
            (self.root / name).write_bytes((package / name).read_bytes())
        git(self.root, "add", "-A")
        git(self.root, "commit", "-m", "publish exact package")
        commit = git(self.root, "rev-parse", "HEAD")
        git(self.root, "push", "origin", "dev")
        self.assertEqual(pub.confirm_update_publication(self.root, package, "dev", commit)["commit"], commit)
        with self.assertRaises(pub.PublicationError):
            pub.confirm_update_publication(self.root, package, "dev", base)

    def test_macos_runner_ci_never_publishes(self):
        self._change_checked_files()
        head = git(self.root, "rev-parse", "HEAD")
        staged = git(self.root, "diff", "--cached", "--name-only")
        with mock.patch.object(pub, "_is_ci", return_value=True):
            with mock.patch.object(pub, "_git",
                                   side_effect=AssertionError("unexpected Git call")):
                self.assertIsNone(pub.publish(self.root))
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), head)
        self.assertEqual(git(self.root, "diff", "--cached", "--name-only"), staged)



if __name__ == "__main__":
    unittest.main(verbosity=2)
