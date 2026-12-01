"""Regression tests for the actual OTA manifest exporter (no PlatformIO needed)."""
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile
import unittest
from unittest.mock import patch
from datetime import datetime, timezone

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))


class Env(dict):
    def __init__(self, root):
        super().__init__()
        self.root = root

    def subst(self, value):
        return {"$PROJECT_DIR": str(self.root), "$PIOENV": "test"}.get(value, value)

    def AddPostAction(self, *args):
        pass


class ManifestTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.binary = self.root / "binary"
        self.binary.mkdir()
        self.file = self.binary / "FlowIO_Nextion_NX4832K035_011-7.0.0.tft"
        self.file.write_bytes(b"test TFT")
        self.manifest = self.binary / "manifest.json"
        self.update = runpy.run_path(
            str(ROOT / "scripts/export_binaries.py"),
            init_globals={"Import": lambda _: None, "env": Env(self.root)}
        )["_update_manifest"]

    def generate(self, day):
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(day)}):
            self.update(destination=self.manifest, publish_full=True)
        return json.loads(self.manifest.read_text(encoding="utf-8"))

    def test_repeat_and_checkout_mtime(self):
        first = self.generate(1)
        original = self.manifest.read_bytes()
        stamp = self.manifest.stat().st_mtime_ns
        os.utime(self.file, (1000000000, 1000000000))
        self.assertEqual(self.generate(2), first)
        self.assertEqual(self.manifest.read_bytes(), original)
        self.assertEqual(self.manifest.stat().st_mtime_ns, stamp)

    def test_changed_binary_and_unchanged_peer(self):
        peer = self.binary / "flowios3-2026.11.1.bin"
        peer.write_bytes(b"firmware")
        first = self.generate(1)
        self.file.write_bytes(b"new TFT!")
        second = self.generate(2)
        entries = lambda m: {e["path"]: e for group in m["artifacts"].values() for e in group}
        self.assertEqual(entries(first)[peer.name], entries(second)[peer.name])
        self.assertNotEqual(entries(first)[self.file.name]["sha256"], entries(second)[self.file.name]["sha256"])
        self.assertNotEqual(entries(first)[self.file.name]["build_date"], entries(second)[self.file.name]["build_date"])
        self.assertEqual(second["release"], "2026.12.02")
        self.assertEqual(second, self.generate(3))

    def test_add_and_remove(self):
        first = self.generate(1)
        peer = self.binary / "flowios3-2026.11.1.bin"
        peer.write_bytes(b"firmware")
        second = self.generate(2)
        self.assertNotEqual(first["generated_at"], second["generated_at"])
        self.assertEqual(first["artifacts"]["nextion"], second["artifacts"]["nextion"])
        peer.unlink()
        third = self.generate(3)
        self.assertEqual(third["artifacts"], first["artifacts"])
        self.assertEqual(third["release"], "2026.12.03")

    def test_preserve_existing_timezone_and_format(self):
        first = self.generate(1)
        first["generated_at"] = "2026-11-30T19:00:00+01:00"
        first["release"] = "2026.11.30"
        first["artifacts"]["nextion"][0]["build_date"] = "2026-08-27T16:13:43+02:00"
        self.manifest.write_bytes(json.dumps(first).encode("utf-8"))
        original = self.manifest.read_bytes()
        self.assertEqual(self.generate(2), first)
        self.assertEqual(self.manifest.read_bytes(), original)

    def test_malformed_json_is_backed_up_and_regenerated(self):
        broken = b'{\n  "schema": "flowio.firmware-manifest.v2",\n  BROKEN\n}'
        self.manifest.write_bytes(broken)
        first = self.generate(1)
        backups = list((self.root / ".pio" / "manifest-recovery")
                       .glob("manifest-invalid-*.json"))
        self.assertEqual(len(backups), 1)
        self.assertEqual(backups[0].read_bytes(), broken)
        self.assertEqual(first["schema"], "flowio.firmware-manifest.v2")
        self.assertEqual(len(first["artifacts"]["nextion"]), 1)
        before = self.manifest.read_bytes()
        self.assertEqual(self.generate(2), first)
        self.assertEqual(self.manifest.read_bytes(), before)
        self.assertEqual(len(list(backups[0].parent.glob("*.json"))), 1)

    def test_local_esp32_manifest_does_not_modify_published_catalogue(self):
        published = self.generate(1)
        canonical_bytes = self.manifest.read_bytes()
        stamp = self.manifest.stat().st_mtime_ns
        local = self.root / ".pio" / "local-release" / "manifest.json"
        firmware = self.binary / "flowios3-2026.11.1.bin"
        filesystem = self.binary / "flowios3-spiffs-2026.11.1.bin"
        firmware.write_bytes(b"firmware release built locally")
        filesystem.write_bytes(b"spiffs release built locally")
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(2)}):
            self.update(destination=local)
        data = json.loads(local.read_text(encoding="utf-8"))
        self.assertIn("flowios3", data["artifacts"])
        self.assertIn("spiffs", data["artifacts"])
        self.assertEqual(data["artifacts"]["nextion"], published["artifacts"]["nextion"])
        self.assertEqual(self.manifest.read_bytes(), canonical_bytes)
        self.assertEqual(self.manifest.stat().st_mtime_ns, stamp)
        self.assertNotEqual(data["artifacts"], published["artifacts"])

        # A second local build may change firmware bytes without touching the
        # tracked manifest. Local diagnostics always reflect those new bytes.
        firmware.write_bytes(b"firmware another local build")
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(3)}):
            self.update(destination=local)
        refreshed = json.loads(local.read_text(encoding="utf-8"))
        self.assertNotEqual(refreshed, data)
        self.assertEqual(self.manifest.read_bytes(), canonical_bytes)

    def test_nextion_only_publish_cannot_stowaway_local_firmware_hash(self):
        first = self.generate(1)
        canonical_bytes = self.manifest.read_bytes()
        firmware = self.binary / "flowios3-2026.11.1.bin"
        filesystem = self.binary / "flowios3-spiffs-2026.11.1.bin"
        firmware.write_bytes(b"local uncommitted firmware")
        filesystem.write_bytes(b"local uncommitted spiffs")

        # A no-op Nextion export cannot dirty the checked-in manifest, even
        # with different ESP32 binaries in binary/.
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(2)}):
            self.update(nextion_only=True)
        self.assertEqual(self.manifest.read_bytes(), canonical_bytes)

        # A *real* Nextion release updates Nextion only. Local firmware hashes
        # are not accidentally mixed into a Nextion Git commit.
        self.file.write_bytes(b"new Nextion TFT release")
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(3)}):
            self.update(nextion_only=True)
        second = json.loads(self.manifest.read_text(encoding="utf-8"))
        self.assertNotEqual(second["artifacts"]["nextion"],
                            first["artifacts"]["nextion"])
        self.assertEqual(second["artifacts"].get("flowios3"),
                         first["artifacts"].get("flowios3"))
        self.assertEqual(second["artifacts"].get("spiffs"),
                         first["artifacts"].get("spiffs"))
        stamp = self.manifest.read_bytes()
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(4)}):
            self.update(nextion_only=True)
        self.assertEqual(self.manifest.read_bytes(), stamp)

    def test_nextion_only_preserves_published_remote_display(self):
        remote = self.binary / "FlowIO_RemoteDisplay_ESP32-2026.12.1.bin"
        remote.write_bytes(b"published remote")
        first = self.generate(1)
        remote.write_bytes(b"locally rebuilt remote")
        self.file.write_bytes(b"new TFT")
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(2)}):
            self.update(nextion_only=True)
        second = json.loads(self.manifest.read_text(encoding="utf-8"))
        self.assertEqual(second["artifacts"]["remote-display"],
                         first["artifacts"]["remote-display"])
        self.assertNotEqual(second["artifacts"]["nextion"],
                            first["artifacts"]["nextion"])
        third = self.generate(3)
        self.assertNotEqual(third["artifacts"]["remote-display"],
                            first["artifacts"]["remote-display"])

    def test_real_git_pull_after_repeated_local_compilations(self):
        import subprocess
        import hashlib
        self.generate(1)
        initial = self.manifest.read_bytes()
        original = self.root
        subprocess.run(["git", "init", "-q", original], check=True)
        subprocess.run(["git", "-C", str(original), "add",
                        "binary/manifest.json", "binary/FlowIO_Nextion_NX4832K035_011-7.0.0.tft"],
                       check=True)
        def commit(directory, message):
            subprocess.run(["git", "-C", str(directory), "-c", "user.name=CI",
                            "-c", "user.email=ci@example.invalid", "commit",
                            "--allow-empty", "-qm", message], check=True)
        commit(original, "published release")
        with tempfile.TemporaryDirectory() as clone_tmp:
            checkout = Path(clone_tmp) / "worktree"
            subprocess.run(["git", "clone", "-q", str(original), str(checkout)],
                           check=True)
            update = runpy.run_path(
                str(ROOT / "scripts/export_binaries.py"),
                init_globals={"Import": lambda _: None, "env": Env(checkout)}
            )["_update_manifest"]
            local = checkout / ".pio/local-release/manifest.json"
            # Git for Windows may checkout tracked JSON with CRLF. Compare
            # against the checkout's exact bytes, not the pre-clone LF file.
            initial = (checkout / "binary/manifest.json").read_bytes()
            (original / "README-test.txt").write_text("1", encoding="utf-8")
            for build in range(1, 5):
                s3 = checkout / "binary/flowios3-2026.11.1.bin"
                s3.write_bytes(bytes([build]) * 4096)
                remote = checkout / "binary/FlowIO_RemoteDisplay_ESP32-1.0.1.bin"
                remote.write_bytes(bytes([build + 10]) * 4096)
                update()
                update(destination=local)
                self.assertEqual((checkout / "binary/manifest.json").read_bytes(),
                                 initial)
                subprocess.run(["git", "-C", str(original), "add", "README-test.txt"],
                               check=True)
                commit(original, f"upstream change {build}")
                result = subprocess.run(
                    ["git", "-C", str(checkout), "pull", "--ff-only"], check=True,
                    capture_output=True, text=True)
                self.assertIn("Updating", result.stdout)
                self.assertEqual((checkout / "binary/manifest.json").read_bytes(),
                                 initial)
                subprocess.run(["git", "-C", str(checkout), "diff", "--exit-code",
                                "--", "binary/manifest.json"], check=True)
                (original / "README-test.txt").write_text(str(build + 1), encoding="utf-8")
            self.assertTrue(local.is_file())
            data = json.loads(local.read_text(encoding="utf-8"))
            self.assertEqual(data["artifacts"]["flowios3"][0]["sha256"],
                             hashlib.sha256(bytes([4]) * 4096).hexdigest())

    def test_build_matrix_does_not_dirty_git_manifest(self):
        import hashlib
        import subprocess
        published = self.generate(1)
        canonical = self.manifest.read_bytes()
        stamp = self.manifest.stat().st_mtime_ns
        subprocess.run(["git", "init", "-q", str(self.root)], check=True)
        subprocess.run(["git", "-C", str(self.root), "add",
                        "binary/manifest.json"], check=True)
        subprocess.run(["git", "-C", str(self.root), "-c", "user.name=CI",
                        "-c", "user.email=ci@example.invalid", "commit", "-qm",
                        "original release"], check=True)
        remote = self.root / "NextionRemoteDisplay" / "binary"
        remote.mkdir(parents=True)
        remote_name = "FlowIO_RemoteDisplay_ESP32-1.0.1.bin"
        local_path = self.root / ".pio/local-release/manifest.json"
        # Four independently built versions, plus no-op and Nextion manifest
        # refresh cycles. None is allowed to change the Git-tracked file.
        for day in (2, 3, 4, 5):
            firmware = b"firmware-" + bytes([day]) * 4096
            (self.binary / "flowios3-2026.11.1.bin").write_bytes(firmware)
            (self.binary / "flowios3-spiffs-2026.11.1.bin").write_bytes(
                b"SPIFFS-" + bytes([day]) * 4096)
            remote_payload = b"REMOTE-" + bytes([day]) * 4096
            (self.binary / remote_name).write_bytes(remote_payload)
            (remote / "manifest.json").write_text(json.dumps({
                "schema": "flowio.remote-display.firmware.v1",
                "product": "Flow.io RemoteDisplay",
                "target": "esp32doit-devkit-v1",
                "version": "1.0.1",
                "firmware": {"file": remote_name, "size": len(remote_payload),
                             "sha256": hashlib.sha256(remote_payload).hexdigest()},
            }), encoding="utf-8")
            with patch.dict(self.update.__globals__, {"datetime": FixedClock(day)}):
                self.update()
                self.update(destination=local_path)
                self.update()
                self.update(nextion_only=True)
            self.assertEqual(self.manifest.read_bytes(), canonical)
            self.assertEqual(self.manifest.stat().st_mtime_ns, stamp)
            diagnostic = json.loads(local_path.read_text(encoding="utf-8"))
            self.assertEqual(diagnostic["artifacts"]["remote-display"][0]["sha256"],
                             hashlib.sha256(remote_payload).hexdigest())
            self.assertEqual(diagnostic["artifacts"]["flowios3"][0]["sha256"],
                             hashlib.sha256(firmware).hexdigest())
            self.assertEqual(diagnostic["artifacts"]["nextion"],
                             published["artifacts"]["nextion"])
            subprocess.run(["git", "-C", str(self.root), "diff", "--exit-code",
                            "--", "binary/manifest.json"], check=True)
        with self.assertRaisesRegex(RuntimeError, "refused full rewrite"):
            self.update(destination=self.manifest)
        self.assertEqual(self.manifest.read_bytes(), canonical)

    def test_nextion_only_published_changes_exclude_remote_and_s3(self):
        import hashlib
        published = self.generate(1)
        remote = self.binary / "FlowIO_RemoteDisplay_ESP32-1.0.1.bin"
        remote.write_bytes(b"locally-new-remote")
        (self.binary / "flowios3-2026.11.1.bin").write_bytes(b"locally-new-s3")
        self.file.write_bytes(b"new-TFT-after-HMI-update")
        with patch.dict(self.update.__globals__, {"datetime": FixedClock(2)}):
            self.update(nextion_only=True)
        current = json.loads(self.manifest.read_text(encoding="utf-8"))
        self.assertNotEqual(current["artifacts"]["nextion"],
                            published["artifacts"]["nextion"])
        self.assertEqual(current["artifacts"].get("flowios3"),
                         published["artifacts"].get("flowios3"))
        self.assertEqual(current["artifacts"].get("remote-display"),
                         published["artifacts"].get("remote-display"))

    def test_invalid_prior_shape_and_encoding_recover(self):
        for bad in (b"[]", b'{"artifacts": []}',
                    b'{"artifacts": {"nextion": {"not": "a list"}}}',
                    bytes([0xff, 0xfe])):
            with self.subTest(bad=bad):
                self.manifest.write_bytes(bad)
                result = self.generate(1)
                self.assertEqual(result["schema"], "flowio.firmware-manifest.v2")
                self.assertEqual(len(result["artifacts"]["nextion"]), 1)
                backups = list((self.root / ".pio" / "manifest-recovery")
                               .glob("manifest-invalid-*.json"))
                self.assertIn(bad, [item.read_bytes() for item in backups])
                self.manifest.unlink()


class FixedClock:
    def __init__(self, day):
        self.day = day

    def now(self, tz):
        return datetime(2026, 12, self.day, 12, tzinfo=timezone.utc).astimezone(tz)


if __name__ == "__main__":
    unittest.main()
