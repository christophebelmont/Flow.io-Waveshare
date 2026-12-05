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
import zipfile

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
    archive = config.get("hmi_archive")
    if archive is None:
        hmi_sha = _sha256(hmi) if hmi.is_file() else None
    else:
        if archive != hmi.name + ".zip":
            raise RuntimeError("Invalid Nextion dual-Home HMI archive name")
        try:
            with zipfile.ZipFile(directory / archive) as zipped:
                if zipped.namelist() != [hmi.name]:
                    raise ValueError("unexpected HMI archive contents")
                with zipped.open(hmi.name) as stream:
                    digest = hashlib.sha256()
                    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                        digest.update(chunk)
                hmi_sha = digest.hexdigest()
        except (OSError, ValueError, RuntimeError, zipfile.BadZipFile) as error:
            raise RuntimeError("Nextion dual-Home HMI archive missing/corrupted; refusing Origin fallback") from error
    if hmi_sha != config["hmi_sha256"]:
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


SMALL_MODEL = "NX4832K035_011"
SMALL_CANDIDATE_DIR = Path("nextion/candidates/compact-3.5-7.0.0")


def active_small_candidate_source(root: Path, version: str) -> Path | None:
    """Fail closed on corrupt/missing compact 3.5 assets, before any OTA copy."""
    root = Path(root)
    marker = root / SMALL_CANDIDATE_DIR / "ACTIVE.json"
    if not marker.is_file():
        return None
    if version != "7.0.0":
        raise RuntimeError(f"3.5 compact candidate requires Nextion 7.0.0, got {version}")
    try:
        info = json.loads(marker.read_text(encoding="utf-8"))
    except (OSError, ValueError, UnicodeError) as error:
        raise RuntimeError(f"Invalid compact 3.5 ACTIVE.json: {error}") from error
    name = f"FlowIO_Nextion_{SMALL_MODEL}-{version}"
    if (not isinstance(info, dict)
            or info.get("mode") != "compact-3.5-test-only"
            or info.get("version") != version
            or info.get("model") != SMALL_MODEL
            or not isinstance(info.get("hmi_sha256"), str)
            or not isinstance(info.get("tft_sha256"), str)
            or not isinstance(info.get("original_tft_sha256"), str)
            or not isinstance(info.get("tft_size"), int)):
        raise RuntimeError("Invalid compact 3.5 candidate ACTIVE.json selection contract")
    source = marker.parent / (name + ".tft")
    hmi = marker.parent / (name + ".HMI")
    release = root / "nextion/releases" / version / (name + ".tft")
    if not hmi.is_file() or _sha256(hmi) != info["hmi_sha256"]:
        raise RuntimeError("Compact 3.5 HMI missing/corrupt, refusing Origin fallback")
    if not release.is_file() or _sha256(release) != info["original_tft_sha256"]:
        raise RuntimeError("Compact 3.5 reference release changed, refusing fallback")
    if (not source.is_file()
            or not 4096 <= source.stat().st_size <= MAX_TFT_BYTES
            or source.stat().st_size != info["tft_size"]):
        raise RuntimeError("Compact 3.5 TFT missing/invalid, refusing Origin fallback")
    with source.open("rb") as stream:
        candidate_header = stream.read(0x32)
    with release.open("rb") as stream:
        original_header = stream.read(0x32)
    if (len(candidate_header) < 0x32 or len(original_header) < 0x32
            or candidate_header[0x0c:0x10] != original_header[0x0c:0x10]
            or candidate_header[0x2e:0x32] != original_header[0x2e:0x32]):
        raise RuntimeError("Compact 3.5 TFT embedded resolution/model ID mismatch")
    if _sha256(source) != info["tft_sha256"]:
        raise RuntimeError("Compact 3.5 TFT SHA-256 mismatch")
    return source


def selected_nextion_sources(root: Path, version: str) -> dict[str, Path]:
    """The same complete fail-closed three-model choice in every export path."""
    selected = active_candidate_sources(root, version)
    small = active_small_candidate_source(root, version)
    if small is not None:
        selected[SMALL_MODEL] = small
    return selected
