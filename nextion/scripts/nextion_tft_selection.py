"""Canonical Nextion TFT paths and hardware/integrity checks."""
import hashlib
import json
from pathlib import Path
import struct

DEVICE_IDS = {
    "NX4832K035_011": bytes.fromhex("be24d31b"),
    "NX8048P050_011": bytes.fromhex("883d9555"),
    "NX8048P070_011": bytes.fromhex("a7ba27da"),
}
MAX_TFT_BYTES = 6 * 1024 * 1024


def validate_tft(path, model):
    path = Path(path)
    if not path.is_file() or not 4096 <= path.stat().st_size <= MAX_TFT_BYTES:
        raise RuntimeError(f"TFT absent ou taille invalide : {path}")
    with path.open("rb") as stream:
        header = stream.read(0x32)
    expected = (480, 320) if model == "NX4832K035_011" else (800, 480)
    if len(header) != 0x32 or struct.unpack_from("<HH", header, 0x0c) != expected or header[0x2e:0x32] != DEVICE_IDS[model]:
        raise RuntimeError(f"TFT incompatible avec {model}: {path}")


def release_sources(root, version, *, verify_manifest=False):
    root = Path(root)
    paths = {model: root / "nextion/releases" / version / f"FlowIO_Nextion_{model}-{version}.tft"
             for model in DEVICE_IDS}
    for model, path in paths.items():
        validate_tft(path, model)
    if verify_manifest:
        manifest = json.loads((root / "nextion/ota-published-manifest.json").read_text())
        for model, path in paths.items():
            entries = [e for e in manifest["artifacts"]["nextion"] if e["version"] == version and e["display_compatibility"] == model]
            with path.open("rb") as stream:
                sha = hashlib.file_digest(stream, "sha256").hexdigest()
            if len(entries) != 1 or entries[0]["path"] != path.name or entries[0]["sha256"] != sha or entries[0]["size"] != path.stat().st_size:
                raise RuntimeError(f"TFT SHA-256/manifeste incohérent : {model}")
    return paths
