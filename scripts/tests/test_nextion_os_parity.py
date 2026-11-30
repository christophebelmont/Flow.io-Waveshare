#!/usr/bin/env python3
"""No-hardware regression of the cross-OS Nextion artifact comparator."""
from __future__ import annotations

import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import verify_nextion_os_parity as parity


class CrossOsParityTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="nextion-parity-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.dest = self.root / "collected"
        self.names = parity.OS_NAMES

        for name in self.names:
            source = self.root / name
            output = source / ".pio/nextion-output"
            for label, rel in parity.ARTIFACTS.items():
                target = output / rel
                target.parent.mkdir(parents=True, exist_ok=True)
                payload = bytearray(b"Nextion" * 1400)
                if label.endswith(("050", "070")):
                    model = "NX8048P050_011" if label.endswith("050") else "NX8048P070_011"
                    struct.pack_into("<HH", payload, 0x0c, 800, 480)
                    payload[0x2e:0x32] = parity.MODEL_IDS[model]
                target.write_bytes(payload)
            for page, target in parity.preview_paths(output).items():
                target.parent.mkdir(parents=True, exist_ok=True)
                dimensions = (480, 320) if page.startswith("035/") else (800, 480)
                Image.new("RGB", dimensions, (10, 80, 120)).save(target)
            binary = source / "binary"
            binary.mkdir()
            (binary / "manifest.json").write_text(json.dumps({
                "artifacts": {"nextion": [
                    {"display_compatibility": model}
                    for model in ("NX4832K035_011", *parity.MODEL_IDS)
                ]}
            }), encoding="utf-8")
            parity.collect(source, name, self.dest)

    def test_equal_firmware_and_previews_pass(self):
        result = parity.compare(self.dest, self.names)
        self.assertEqual(result["failures"], [])
        self.assertTrue((self.dest / "parity-report.md").is_file())

    def test_pixel_difference_is_reported_and_rejected(self):
        target = self.dest / "windows-latest" / "previews/800/pageHome.png"
        Image.new("RGB", (800, 480), (230, 15, 20)).save(target)
        data = json.loads((self.dest / "windows-latest/report.json").read_text(
            encoding="utf-8"))
        data["previews"]["800/pageHome"]["sha256"] = parity.sha(target)
        (self.dest / "windows-latest/report.json").write_text(
            json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "changed-pixels"):
            parity.compare(self.dest, self.names)
        self.assertIn("changed-pixels", (self.dest / "parity-report.md").read_text())

    def test_embedded_model_change_is_rejected(self):
        report = self.dest / "macos-latest" / "report.json"
        data = json.loads(report.read_text(encoding="utf-8"))
        data["artifacts"]["TFT/070"]["device_id"] = "00000000"
        report.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "different hardware identity"):
            parity.compare(self.dest, self.names)

    def test_large_binary_size_change_is_rejected(self):
        report = self.dest / "ubuntu-latest" / "report.json"
        data = json.loads(report.read_text(encoding="utf-8"))
        data["artifacts"]["HMI/800"]["size"] *= 2
        report.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "build size delta"):
            parity.compare(self.dest, self.names)

    def test_wrong_python_minor_version_is_rejected(self):
        report = self.dest / "windows-latest" / "report.json"
        data = json.loads(report.read_text(encoding="utf-8"))
        data["python"] = "3.14.0"
        report.write_text(json.dumps(data), encoding="utf-8")
        with self.assertRaisesRegex(RuntimeError, "Non-parity interpreter"):
            parity.compare(self.dest, self.names)


if __name__ == "__main__":
    unittest.main(verbosity=2)
