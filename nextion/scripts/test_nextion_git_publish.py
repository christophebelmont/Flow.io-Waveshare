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
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.root = self.base / "Flow.io-Waveshare"
        self.root.mkdir()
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
        git(self.root, "commit", "-m", "initial baseline")
        git(self.root, "remote", "add", "origin", str(self.remote))
        git(self.root, "push", "-u", "origin", "dev")
        self.real_github_origin = pub._github_origin
        self.patches = [
            mock.patch.object(pub, "_is_ci", return_value=False),
            mock.patch.object(pub, "_github_origin", return_value=True),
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
        self.assertIn("binary/manifest.json", files)
        for model in pub.MODELS:
            self.assertIn(f"binary/FlowIO_Nextion_{model}-7.0.0.tft", files)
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
        git(self.root, "add", "-f", "-A", "--", *[x for x in paths if x.startswith("binary/")])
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


if __name__ == "__main__":
    unittest.main(verbosity=2)
