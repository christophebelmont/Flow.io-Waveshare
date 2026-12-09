#!/usr/bin/env python3
"""Real OTA catalog regeneration, clone bootstrap and repeated git-pull tests."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from datetime import datetime, timezone

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT / "nextion" / "scripts"))


class Env(dict):
    def __init__(self, root):
        super().__init__()
        self.root = Path(root)

    def subst(self, value):
        return {"$PROJECT_DIR": str(self.root), "$PIOENV": "test"}.get(value, value)

    def AddPostAction(self, *args, **kwargs):
        pass


class FixedClock:
    def __init__(self, day):
        self.day = day

    def now(self, tz):
        return datetime(2026, 12, self.day, 12, tzinfo=timezone.utc).astimezone(tz)


def git(root, *args, check=True):
    return subprocess.run(
        ["git", "-C", str(root), *args],
        text=True, capture_output=True, check=check)


class ManifestTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.binary = self.root / "binary"
        self.binary.mkdir()
        self.tft = self.binary / "FlowIO_Nextion_NX4832K035_011-7.0.0.tft"
        self.tft.write_bytes(b"checked 3.5 TFT")
        self.manifest = self.binary / "manifest.json"
        self.update = self.exporter(self.root)

    @staticmethod
    def exporter(root):
        return runpy.run_path(
            str(ROOT / "scripts/export_binaries.py"),
            init_globals={"Import": lambda _: None, "env": Env(root)},
        )["_update_manifest"]

    def generate(self, day=1, **kwargs):
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(day)}):
            self.update(**kwargs)
        return json.loads(self.manifest.read_text(encoding="utf-8"))

    def test_clone_seed_and_atomic_live_mirror(self):
        first = self.generate()
        expected = self.manifest.read_bytes()
        mirror = self.root / ".pio/local-release/manifest.json"
        self.assertEqual(mirror.read_bytes(), expected)
        mtime = self.manifest.stat().st_mtime_ns
        os.utime(self.tft, (1000000000, 1000000000))
        self.assertEqual(first, self.generate(2))
        self.assertEqual(self.manifest.stat().st_mtime_ns, mtime)
        self.assertEqual(mirror.read_bytes(), expected)
        mirror.unlink()
        self.generate(3)
        self.assertEqual(mirror.read_bytes(), expected)

    def test_every_compilation_refreshes_live_manifest_and_hashes(self):
        self.generate()
        old = self.manifest.read_bytes()
        s3 = self.binary / "flowios3-2026.11.1.bin"
        spiffs = self.binary / "flowios3-spiffs-2026.11.1.bin"
        for day in (2, 3, 4, 5):
            s3.write_bytes(bytes([day]) * 4096)
            spiffs.write_bytes(b"SPIFFS" + bytes([day]) * 4096)
            current = self.generate(day)
            self.assertNotEqual(self.manifest.read_bytes(), old)
            self.assertEqual(current["artifacts"]["flowios3"][0]["sha256"],
                             hashlib.sha256(s3.read_bytes()).hexdigest())
            self.assertEqual(current["artifacts"]["spiffs"][0]["sha256"],
                             hashlib.sha256(spiffs.read_bytes()).hexdigest())
            self.assertEqual(self.manifest.read_bytes(),
                             (self.root / ".pio/local-release/manifest.json").read_bytes())
            old = self.manifest.read_bytes()
            self.assertEqual(current, self.generate(day))
        spiffs.unlink()
        removed = self.generate(6)
        self.assertFalse(removed["artifacts"].get("spiffs"))

    def test_nextion_manifest_refresh_reflects_real_tft(self):
        initial = self.generate()
        self.tft.write_bytes(b"modified validated TFT")
        updated = self.generate(2)
        self.assertNotEqual(initial["artifacts"]["nextion"],
                            updated["artifacts"]["nextion"])
        self.assertEqual(updated["artifacts"]["nextion"][0]["sha256"],
                         hashlib.sha256(self.tft.read_bytes()).hexdigest())

    def test_active_remote_firmware_replaces_older_versions(self):
        old = self.binary / "FlowIO_RemoteDisplay_ESP32-1.0.1.bin"
        old.write_bytes(b"old")
        active = self.binary / "FlowIO_RemoteDisplay_ESP32-2026.12.1.bin"
        active.write_bytes(b"new")
        remote = self.root / "NextionRemoteDisplay/binary"
        remote.mkdir(parents=True)
        (remote / "manifest.json").write_text(json.dumps({
            "schema": "flowio.remote-display.firmware.v1",
            "product": "Flow.io RemoteDisplay",
            "target": "esp32doit-devkit-v1",
            "version": "2026.12.1",
            "firmware": {"file": active.name, "size": active.stat().st_size,
                         "sha256": hashlib.sha256(active.read_bytes()).hexdigest()},
        }), encoding="utf-8")
        selected = self.generate()["artifacts"]["remote-display"]
        self.assertEqual(len(selected), 1)
        self.assertEqual(selected[0]["version"], "2026.12.1")
        self.assertEqual(selected[0]["path"], active.name)
        active.write_bytes(b"changed")
        with self.assertRaisesRegex(RuntimeError, "SHA/size mismatch"):
            self.generate(2)

    def test_invalid_prior_manifest_backed_up_before_regeneration(self):
        broken = b'{"artifacts": WRONG}'
        self.manifest.write_bytes(broken)
        current = self.generate()
        self.assertEqual(current["schema"], "flowio.firmware-manifest.v2")
        backups = list((self.root / ".pio/manifest-recovery").glob("manifest-invalid-*.json"))
        self.assertEqual(len(backups), 1)
        self.assertEqual(backups[0].read_bytes(), broken)

    def test_clone_20_builds_and_fast_forward_pulls(self):
        # Only the publication snapshot is tracked; the live catalogue is local.
        self.generate(1)
        seed_repo = self.root
        published = seed_repo / "nextion/ota-published-manifest.json"
        published.parent.mkdir()
        published.write_bytes(self.manifest.read_bytes())
        (seed_repo / ".gitignore").write_text(
            (ROOT / ".gitignore").read_text(encoding="utf-8"), encoding="utf-8")
<<<<<<< HEAD
=======
        (seed_repo / ".gitattributes").write_bytes((ROOT / ".gitattributes").read_bytes())
>>>>>>> stephdust/dev
        (seed_repo / "source.txt").write_text("0", encoding="utf-8")
        git(seed_repo, "init", "-q")
        git(seed_repo, "config", "user.name", "Flowio tests")
        git(seed_repo, "config", "user.email", "flowio@example.invalid")
<<<<<<< HEAD
        git(seed_repo, "add", ".gitignore", "source.txt", "nextion/ota-published-manifest.json")
=======
        git(seed_repo, "add", ".gitignore", ".gitattributes", "source.txt", "nextion/ota-published-manifest.json")
>>>>>>> stephdust/dev
        git(seed_repo, "commit", "-qm", "published OTA snapshot")

        with tempfile.TemporaryDirectory() as work:
            checkout = Path(work) / "clone"
            subprocess.run(["git", "clone", "-q", "-c", "core.autocrlf=true", str(seed_repo), str(checkout)], check=True)
            generated = checkout / "binary/manifest.json"
            self.assertFalse(generated.exists())
            snapshot = checkout / "nextion/ota-published-manifest.json"
            original_seed = snapshot.read_bytes()
            generated.parent.mkdir()
            (generated.parent / self.tft.name).write_bytes(self.tft.read_bytes())
            update = self.exporter(checkout)
            update()
            self.assertEqual(generated.read_bytes(), original_seed)
            self.assertEqual((checkout / ".pio/local-release/manifest.json").read_bytes(),
                             original_seed)
            s3 = checkout / "binary/flowios3-2026.11.1.bin"
            active = checkout / "binary/FlowIO_RemoteDisplay_ESP32-2026.12.1.bin"
            descriptor = checkout / "NextionRemoteDisplay/binary/manifest.json"
            descriptor.parent.mkdir(parents=True)
            for i in range(1, 21):
                s3.write_bytes(bytes([i]) * 4096)
                active.write_bytes(b"remote" + bytes([i]) * 4096)
                descriptor.write_text(json.dumps({
                    "schema": "flowio.remote-display.firmware.v1",
                    "product": "Flow.io RemoteDisplay",
                    "target": "esp32doit-devkit-v1",
                    "version": "2026.12.1",
                    "firmware": {
                        "file": active.name,
                        "size": active.stat().st_size,
                        "sha256": hashlib.sha256(active.read_bytes()).hexdigest(),
                    },
                }), encoding="utf-8")
                update()
                live = generated.read_bytes()
                self.assertNotEqual(live, original_seed)
                meta = json.loads(live.decode("utf-8"))
                self.assertEqual(meta["artifacts"]["remote-display"][0]["version"],
                                 "2026.12.1")
                self.assertEqual(meta["artifacts"]["flowios3"][0]["sha256"],
                                 hashlib.sha256(s3.read_bytes()).hexdigest())
                self.assertEqual(meta["artifacts"]["remote-display"][0]["sha256"],
                                 hashlib.sha256(active.read_bytes()).hexdigest())
                self.assertEqual(meta["artifacts"]["nextion"][0]["sha256"],
                                 hashlib.sha256(self.tft.read_bytes()).hexdigest())
                self.assertEqual(live, (checkout / ".pio/local-release/manifest.json").read_bytes())
                self.assertFalse(git(checkout, "ls-files", "--",
                                     "binary/manifest.json").stdout.strip())
                git(checkout, "check-ignore", "-q", "binary/manifest.json")
                self.assertFalse(git(checkout, "status", "--porcelain",
                                     "--", "binary/manifest.json").stdout.strip())

                # Pull upstream changes without losing the generated local catalogue.
                (seed_repo / "source.txt").write_text(str(i), encoding="utf-8")
                git(seed_repo, "add", "source.txt")
                git(seed_repo, "commit", "-qm", f"upstream work {i}")
                git(checkout, "pull", "--ff-only")
                self.assertEqual((checkout / "source.txt").read_text(encoding="utf-8"), str(i))
                self.assertEqual(generated.read_bytes(), live)
                self.assertEqual(snapshot.read_bytes(), original_seed)
                self.assertFalse(git(checkout, "status", "--porcelain",
                                     "--", "binary/manifest.json").stdout.strip())


if __name__ == "__main__":
    unittest.main()
