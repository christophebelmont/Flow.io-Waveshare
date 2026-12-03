#!/usr/bin/env python3
"""Explicit 5/7-inch TFT test selection, shared by firmware and Nextion export.

An ACTIVE.json tracked in the dedicated skin branch makes 800x480 test images
the authoritative OTA sources. Missing/corrupted candidates are fatal: never
silently downgrade to the old Origin TFT. No marker means normal official
releases (e.g. on dev/upstream), with unchanged behavior.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import struct

CANDIDATE_DIR = Path("nextion/candidates/dual-home-7.0.0")
ACTIVE_FILE = CANDIDATE_DIR / "ACTIVE.json"
DEVICE_IDS = {
    "NX8048P050_011": bytes.fromhex("883d9555"),
    "NX8048P070_011": bytes.fromhex("a7ba27da"),
}
MAX_TFT_BYTES = 6 * 1024 * 1024


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def active_candidate_sources(root: Path, version: str) -> dict[str, Path]:
    """Return verified test TFTs, or {} when no explicit opt-in is tracked.

    The check runs before any copy/manifest mutation. Hashes pin the HMI and
    both model-specific TFTs to the same validated eleven-page candidate.
    """
    root = Path(root)
    marker = root / ACTIVE_FILE
    if not marker.is_file():
        return {}
    if version != "7.0.0":
        raise RuntimeError(f"Nextion dual-Home candidate requires 7.0.0, got {version}")
    try:
        config = json.loads(marker.read_text(encoding="utf-8"))
    except (OSError, ValueError, UnicodeError) as error:
        raise RuntimeError(f"invalid Nextion candidate ACTIVE.json: {error}") from error
    if (not isinstance(config, dict)
            or config.get("mode") != "dual-home-test-only"
            or config.get("version") != version
            or not isinstance(config.get("sha256"), dict)
            or set(config["sha256"]) != set(DEVICE_IDS)
            or not isinstance(config.get("hmi_sha256"), str)):
        raise RuntimeError("invalid Nextion dual-Home ACTIVE.json selection contract")

    directory = marker.parent
    hmi = directory / f"FlowIO_Nextion_NX8048P050_011-{version}.HMI"
    if not hmi.is_file() or _sha256(hmi) != config["hmi_sha256"]:
        raise RuntimeError("Nextion dual-Home HMI missing/corrupted; refusing Origin fallback")

    selected = {}
    for model, device_id in DEVICE_IDS.items():
        path = directory / f"FlowIO_Nextion_{model}-{version}.tft"
        if not path.is_file() or not 4096 <= path.stat().st_size <= MAX_TFT_BYTES:
            raise RuntimeError(f"Nextion dual-Home TFT missing/invalid: {path}")
        with path.open("rb") as stream:
            header = stream.read(0x32)
        if (len(header) < 0x32
                or struct.unpack_from("<HH", header, 0x0c) != (800, 480)
                or header[0x2e:0x32] != device_id):
            raise RuntimeError(f"Nextion dual-Home TFT wrong hardware target: {path}")
        if _sha256(path) != config["sha256"][model]:
            raise RuntimeError(f"Nextion dual-Home TFT SHA-256 mismatch: {path}")
        selected[model] = path

    return selected
