#!/usr/bin/env python3
"""Regression: stale RemoteDisplay .bin files must not break shared OTA export.

Uses the REAL scripts/export_binaries.py generator and a temporary directory.
No ESP32, SPIFFS, TFT source, release host or firmware build is modified.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import runpy
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))


class _FakeEnv(dict):
    def __init__(self, root: Path) -> None:
        super().__init__()
        self.root = root

    def subst(self, variable: str) -> str:
        return {"$PROJECT_DIR": str(self.root),
                "$PIOENV": "remote-catalog-test"}.get(variable, variable)

    def get(self, name, default=None):
        return super().get(name, default)

    def AddPostAction(self, *args, **kwargs):
        return None


class RemoteCatalogSelectionTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="remote-catalog-test-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.binary = self.root / "binary"
        self.binary.mkdir()
        self.remote = self.root / "NextionRemoteDisplay" / "binary"
        self.remote.mkdir(parents=True)
        exporter = runpy.run_path(
            str(ROOT / "scripts/export_binaries.py"),
            init_globals={"Import": lambda _name: None, "env": _FakeEnv(self.root)}
        )["_update_manifest"]
        self.generator = lambda: exporter(
            destination=self.root / ".pio/local-release/manifest.json")

    def add_firmware(self, version: str) -> dict:
        name = f"FlowIO_RemoteDisplay_ESP32-{version}.bin"
        path = self.binary / name
        payload = (f"ESP32-OTA-{version}".encode() * 400)[:4500]
        path.write_bytes(payload)
        return {
            "file": name,
            "size": len(payload),
            "sha256": hashlib.sha256(payload).hexdigest(),
        }

    def select(self, version: str, firmware: dict) -> None:
        manifest = {
            "schema": "flowio.remote-display.firmware.v1",
            "product": "Flow.io RemoteDisplay",
            "target": "esp32doit-devkit-v1",
            "version": version,
            "firmware": firmware,
        }
        (self.remote / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")

    def entries(self) -> list:
        return json.loads((self.root / ".pio/local-release/manifest.json").read_text(
            encoding="utf-8")).get("artifacts", {}).get("remote-display", [])

    def test_archived_versions_do_not_mask_current_without_deleting_old(self):
        older = self.add_firmware("0.7.2")
        previous = self.add_firmware("0.7.3")
        current = self.add_firmware("1.0.1")
        self.select("1.0.1", current)
        self.generator()
        entries = self.entries()
        self.assertEqual(len(entries), 1)
        self.assertEqual(entries[0]["version"], "1.0.1")
        self.assertEqual(entries[0]["path"], current["file"])
        self.assertEqual(entries[0]["sha256"], current["sha256"])
        self.assertTrue((self.binary / older["file"]).is_file())
        self.assertTrue((self.binary / previous["file"]).is_file())

    def test_current_older_version_also_selected(self):
        older = self.add_firmware("0.7.2")
        self.add_firmware("1.0.1")
        self.select("0.7.2", older)
        self.generator()
        self.assertEqual(self.entries()[0]["version"], "0.7.2")

    def test_size_and_sha_mismatch_omits_remote_display_without_blocking(self):
        self.add_firmware("0.7.2")
        current = self.add_firmware("1.0.1")
        for value in (dict(current, size=current["size"] + 1),
                      dict(current, sha256="0" * 64)):
            with self.subTest(value=value):
                self.select("1.0.1", value)
                self.generator()  # a local, non-reproducible build never blocks
                self.assertEqual(self.entries(), [])  # but is never published

    def test_stale_descriptor_without_firmware_does_not_block_controller(self):
        # Windows build: legacy RemoteDisplay 0.7.2 descriptor survives,
        # but the Flow.io shared binary/ directory has no RemoteDisplay BIN.
        self.select("0.7.2", {
            "file": "FlowIO_RemoteDisplay_ESP32-0.7.2.bin",
            "size": 5000,
            "sha256": "a" * 64,
        })
        (self.binary / "flowios3-2026.11.1.bin").write_bytes(b"FlowIO build")
        (self.binary / "flowios3-spiffs-2026.11.1.bin").write_bytes(b"SPIFFS build")
        self.generator()
        self.assertEqual(self.entries(), [])
        manifest = json.loads((self.root / ".pio/local-release/manifest.json").read_text(
            encoding="utf-8"))
        self.assertIn("flowios3", manifest["artifacts"])
        self.assertIn("spiffs", manifest["artifacts"])

    def test_missing_current_firmware_does_not_block_controller(self):
        current = self.add_firmware("1.0.1")
        self.select("1.0.1", current)
        (self.binary / current["file"]).unlink()
        self.generator()
        self.assertEqual(self.entries(), [])

    def test_stale_descriptor_never_advertises_other_version(self):
        # Even if the shared catalogue contains a newer .bin, a stale
        # descriptor may not select or falsely advertise that other image.
        self.add_firmware("1.0.1")
        self.select("0.7.2", {
            "file": "FlowIO_RemoteDisplay_ESP32-0.7.2.bin",
            "size": 5000,
            "sha256": "a" * 64,
        })
        self.generator()
        self.assertEqual(self.entries(), [])
        self.assertTrue((self.binary / "FlowIO_RemoteDisplay_ESP32-1.0.1.bin").is_file())

    def test_stale_073_descriptor_does_not_advertise_101(self):
        self.add_firmware("1.0.1")
        self.select("0.7.3", {
            "file": "FlowIO_RemoteDisplay_ESP32-0.7.3.bin",
            "size": 5000,
            "sha256": "a" * 64,
        })
        self.generator()
        self.assertEqual(self.entries(), [])

    def test_multiple_candidates_without_descriptor_omitted_without_blocking(self):
        self.add_firmware("0.7.2")
        self.add_firmware("1.0.1")
        self.generator()
        self.assertEqual(self.entries(), [])

    def test_single_candidate_without_descriptor_remains_compatible(self):
        current = self.add_firmware("1.0.1")
        self.generator()
        self.assertEqual(self.entries()[0]["path"], current["file"])

    def test_invalid_descriptor_omits_remote_display_without_blocking(self):
        current = self.add_firmware("1.0.1")
        self.select("1.0.1", current)
        path = self.remote / "manifest.json"
        bad = json.loads(path.read_text(encoding="utf-8"))
        bad["version"] = "1.0.1?x"
        path.write_text(json.dumps(bad), encoding="utf-8")
        self.generator()
        self.assertEqual(self.entries(), [])


if __name__ == "__main__":
    unittest.main(verbosity=2)
