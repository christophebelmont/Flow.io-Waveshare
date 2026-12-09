#!/usr/bin/env python3
"""Persistent, cross-platform change tracking for Nextion HMI/nxwright pairs.

One HMI-first validated receipt per family is versioned alongside derived nxwright sources.
The receipt is updated only after both forms have passed the full build.
The first migration must be explicitly reconciled; timestamps and Git
commit order are never treated as evidence that graphics are equivalent.
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path

VERSION = "7.0.0"
MODELS = ("NX4832K035_011", "NX8048P050_011")
# Format 3 proves that TFTs were built from the official HMI.
# Former format-2 receipts were only bidirectional reconciliation proofs.
# Force one HMI-driven migration before trusting the fast no-op path.
FORMAT = 3
SMALL_GENERATORS = (
    "font_compat.py", "render_nx_home.py", "render_nx_switches.py",
    "render_nx_config.py", "render_nx_alarms.py", "render_nx_reboot.py",
)
LARGE_GENERATORS = (
    "render_nextion_800x480_wifi.py",
    "render_nextion_800x480_ui_assets.py",
)


def sha(path: Path) -> str:
    with path.open("rb") as stream:
        digest = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def _fingerprint_sha(path: Path) -> str:
    """Hash text inputs independently of the host's Git checkout line endings.

    Git core.autocrlf on Windows may materialize CRLF whereas Linux/macOS
    receive LF. The format-3 receipt must describe the logical nxwright
    sources, not a particular workstation's newline convention. Native
    image and font bytes remain strictly byte-for-byte authenticated.
    """
    if path.suffix.lower() not in (".nx", ".toml", ".py"):
        return sha(path)
    return hashlib.sha256(path.read_bytes().replace(b"\r\n", b"\n")).hexdigest()


def source_path(root: Path, model: str) -> Path:
    if model not in MODELS:
        raise ValueError(f"Unknown Nextion source model: {model}")
    return root / "nextion" / "releases" / VERSION / f"FlowIO_Nextion_{model}-{VERSION}" / "source"


def hmi_path(root: Path, model: str) -> Path:
    source_path(root, model)
    return root / "nextion" / "releases" / VERSION / f"FlowIO_Nextion_{model}-{VERSION}.HMI"


def receipt_path(root: Path, model: str) -> Path:
    return source_path(root, model).parent / "editor-sync.json"


def fingerprint(root: Path, model: str, *, extracted: Path | None = None) -> str:
    """Versioned sources, generator source code and shared graphics assets.

    Excludes ignored compiler artifacts, generated PNG previews and test
    output. Does not depend on path separators or the host Python version.
    """
    canonical = source_path(root, model)
    sources = extracted if extracted is not None else canonical
    if not (sources / "app.toml").is_file():
        raise RuntimeError(f"Missing Nextion sources: {sources}")
    scripts = root / "nextion" / "scripts"
    generators = SMALL_GENERATORS if model == MODELS[0] else LARGE_GENERATORS
    inputs = [p for p in sources.rglob("*") if p.is_file()]
    inputs += [scripts / name for name in generators]
    assets = root / "nextion" / "assets"
    if assets.is_dir():
        inputs += [p for p in assets.rglob("*") if p.is_file()]
    digest = hashlib.sha256()
    def logical(path):
        return (canonical / path.relative_to(sources) if path.is_relative_to(sources) else path).relative_to(root).as_posix()
    for path in sorted(inputs, key=logical):
        if not path.is_file():
            raise RuntimeError(f"Missing Nextion renderer: {path}")
        if "__pycache__" in path.parts or path.suffix in (".pyc", ".pyo"):
            continue
        digest.update(logical(path).encode("utf-8"))
        digest.update(b"\0")
        digest.update(bytes.fromhex(_fingerprint_sha(path)))
    return digest.hexdigest()


def load(root: Path, model: str) -> dict | None:
    receipt = receipt_path(root, model)
    if not receipt.is_file():
        return None
    try:
        record = json.loads(receipt.read_text(encoding="utf-8"))
    except (ValueError, OSError) as exc:
        raise RuntimeError(f"Invalid Nextion sync receipt {receipt}: {exc}") from exc
    if record.get("import_format") != FORMAT:
        # Legacy receipts contain only the HMI digest. They cannot establish
        # whether a source-only edit occurred; a one-time migration is required.
        return None
    for field in ("hmi_sha256", "source_sha256"):
        value = record.get(field)
        if not isinstance(value, str) or len(value) != 64 or any(
                c not in "0123456789abcdef" for c in value):
            raise RuntimeError(f"Invalid {field} in Nextion receipt {receipt}")
    return record


def classify(root: Path, model: str) -> str:
    """Return: bootstrap, clean, hmi, source, or both."""
    hmi = hmi_path(root, model)
    if not hmi.is_file():
        raise RuntimeError(f"Missing editable HMI: {hmi}")
    record = load(root, model)
    if record is None:
        return "bootstrap"
    hmi_changed = sha(hmi) != record["hmi_sha256"]
    source_changed = fingerprint(root, model) != record["source_sha256"]
    if hmi_changed and source_changed:
        return "both"
    if hmi_changed:
        return "hmi"
    if source_changed:
        return "source"
    return "clean"


def record(root: Path, model: str) -> dict:
    return {"import_format": FORMAT,
            "hmi_sha256": sha(hmi_path(root, model)),
            "source_sha256": fingerprint(root, model)}


def write(root: Path, model: str) -> None:
    target = receipt_path(root, model)
    result = record(root, model)
    if target.is_file():
        try:
            if json.loads(target.read_text(encoding="utf-8")) == result:
                return
        except ValueError:
            pass
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_name(target.name + ".nextion-tmp")
    try:
        tmp.write_text(json.dumps(result, sort_keys=True, indent=2) + "\n",
                       encoding="utf-8")
        os.replace(tmp, target)
    finally:
        tmp.unlink(missing_ok=True)
