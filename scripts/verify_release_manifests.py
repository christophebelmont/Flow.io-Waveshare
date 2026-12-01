#!/usr/bin/env python3
"""Block OTA releases with missing or mismatched Flow.io, TFT or RemoteDisplay files.

The OTA web UI uses binary/manifest.json (Flow.io + SPIFFS + Nextion).
RemoteDisplay's classic ESP32 has a separate firmware manifest and upload endpoint.
The two schemas must not be conflated.
"""
from __future__ import annotations

import argparse
import configparser
import hashlib
import json
from pathlib import Path
import zipfile


MODELS = ("NX4832K035_011", "NX8048P050_011", "NX8048P070_011")


def _check(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError("[OTA-MANIFEST] " + message)


def _json(path: Path) -> dict:
    _check(path.is_file(), f"missing {path}")
    obj = json.loads(path.read_text(encoding="utf-8"))
    _check(isinstance(obj, dict), f"invalid JSON object {path}")
    return obj


def _sha(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _verify_file(folder: Path, entry: dict, expected_name: str) -> Path:
    _check(isinstance(entry, dict), f"missing metadata for {expected_name}")
    _check(entry.get("path", entry.get("file")) == expected_name,
           f"wrong filename for {expected_name}")
    path = folder / expected_name
    _check(path.is_file() and path.stat().st_size > 0, f"missing/empty {path}")
    _check(entry.get("size") == path.stat().st_size, f"size mismatch: {path}")
    _check(entry.get("sha256") == _sha(path), f"SHA-256 mismatch: {path}")
    return path


def _selected_version(root: Path, key: str) -> str:
    cfg = configparser.ConfigParser(interpolation=None)
    _check(bool(cfg.read(root / "platformio.ini", encoding="utf-8")),
           "missing platformio.ini")
    value = cfg.get("common", key).strip().strip("\\'\\\"")
    _check(bool(value), f"empty {key}")
    return value


def _one_artifact(manifest: dict, category: str, filename: str) -> dict:
    items = manifest.get("artifacts", {}).get(category, [])
    _check(isinstance(items, list), f"invalid category {category}")
    matches = [e for e in items if isinstance(e, dict) and e.get("path") == filename]
    _check(len(matches) == 1, f"expected one {category}/{filename}, found {len(matches)}")
    return matches[0]


def verify_main_manifest(root: Path, *, manifest_path: Path | None = None,
                         require_remote: bool = False) -> None:
    binary = root / "binary"
    manifest = _json(manifest_path if manifest_path is not None else binary / "manifest.json")
    _check(manifest.get("schema") == "flowio.firmware-manifest.v2",
           "main manifest schema changed")
    version = _selected_version(root, "firmware_version")
    tft_version = _selected_version(root, "nextion_firmware_version")
    firmware_name = f"flowios3-{version}.bin"
    spiffs_name = f"flowios3-spiffs-{version}.bin"
    for category, name, kind, target, route in (
        ("flowios3", firmware_name, "esp32-firmware", "flowios3", "/fwupdate/waveshare"),
        ("spiffs", spiffs_name, "esp32-spiffs", "spiffs", "/fwupdate/spiffs"),
    ):
        entry = _one_artifact(manifest, category, name)
        _check(entry.get("version") == version and entry.get("kind") == kind
               and entry.get("target") == target and entry.get("route") == route,
               f"wrong OTA target/version for {name}")
        _verify_file(binary, entry, name)

    nextion = manifest.get("artifacts", {}).get("nextion", [])
    _check(isinstance(nextion, list), "missing Nextion category")
    current = [e for e in nextion if isinstance(e, dict)
               and e.get("version") == tft_version]
    _check(len(current) == len(MODELS),
           f"need {len(MODELS)} TFT files for Nextion {tft_version}, got {len(current)}")
    _check({e.get("display_compatibility") for e in current} == set(MODELS),
           "Nextion model set incomplete or mismatched")
    for model in MODELS:
        filename = f"FlowIO_Nextion_{model}-{tft_version}.tft"
        entry = _one_artifact(manifest, "nextion", filename)
        _check(entry.get("version") == tft_version
               and entry.get("display_compatibility") == model
               and entry.get("target") == "nextion"
               and entry.get("kind") == "nextion-tft"
               and entry.get("route") == "/fwupdate/nextion",
               f"wrong Nextion OTA fields for {filename}")
        _verify_file(binary, entry, filename)

    # A fully integrated release may expose RemoteDisplay as an *additional*
    # OTA target. It must never be treated as an S3 image or paired SPIFFS.
    remote_catalog = manifest.get("artifacts", {}).get("remote-display", [])
    if require_remote:
        _check(bool(remote_catalog), "missing active RemoteDisplay in integrated OTA catalogue")
    if remote_catalog:
        _check(isinstance(remote_catalog, list) and len(remote_catalog) == 1,
               "expected exactly one RemoteDisplay release entry")
        remote = remote_catalog[0]
        name = str(remote.get("path", ""))
        _check(name.startswith("FlowIO_RemoteDisplay_ESP32-") and name.endswith(".bin"),
               "unexpected RemoteDisplay firmware filename")
        _check(remote.get("target") == "remote-display"
               and remote.get("kind") == "esp32-firmware"
               and remote.get("route") == "/api/system/firmware",
               "RemoteDisplay firmware must target the distant ESP32")
        _verify_file(binary, remote, name)
        if require_remote:
            descriptor = _json(root / "NextionRemoteDisplay" / "binary" / "manifest.json")
            expected = descriptor["firmware"]
            _check(name == expected["file"] and remote["sha256"] == expected["sha256"]
                   and remote["size"] == expected["size"], "shared RemoteDisplay differs from active standalone firmware")

    # Paired OTA has its own manifest. Keep that schema unchanged.
    release = _json(binary / "release.json")
    _check(release.get("version") == version and release.get("hardware") == "WaveshareESP32S3",
           "paired release version or board mismatch")
    versioned = _json(binary / f"flowio-release-{version}.json")
    _check(release == versioned, "paired remote release manifests disagree")
    for key, name in (("firmware", firmware_name), ("filesystem", spiffs_name)):
        _verify_file(binary, release.get(key), name)

    zip_path = binary / f"flowio-{version}.zip"
    _check(zip_path.is_file(), f"missing paired OTA ZIP {zip_path}")
    with zipfile.ZipFile(zip_path) as archive:
        _check(archive.namelist() == ["manifest.json", "firmware.bin", "spiffs.bin"],
               "wrong files in paired OTA ZIP")
        packaged = json.loads(archive.read("manifest.json"))
        for key, name, zipped in (
            ("firmware", firmware_name, "firmware.bin"),
            ("filesystem", spiffs_name, "spiffs.bin"),
        ):
            meta = packaged.get(key, {})
            _check(meta.get("file") == zipped, f"wrong ZIP manifest {key} path")
            _check(meta.get("size") == (binary / name).stat().st_size,
                   f"wrong ZIP manifest {key} size")
            _check(meta.get("sha256") == _sha(binary / name),
                   f"wrong ZIP manifest {key} checksum")
            _check(hashlib.sha256(archive.read(zipped)).hexdigest() == meta["sha256"],
                   f"wrong ZIP payload checksum for {key}")
    print(f"PASS: Flow.io {version}, paired SPIFFS OTA and all {len(MODELS)} Nextion {tft_version} TFTs")


def verify_remote_manifest(root: Path) -> None:
    binary = root / "NextionRemoteDisplay" / "binary"
    manifest = _json(binary / "manifest.json")
    _check(manifest.get("schema") == "flowio.remote-display.firmware.v1",
           "RemoteDisplay manifest schema changed")
    version = str(manifest.get("version", ""))
    _check(bool(version) and manifest.get("product") == "Flow.io RemoteDisplay"
           and manifest.get("target") == "esp32doit-devkit-v1",
           "wrong RemoteDisplay product, target or version")
    filename = f"FlowIO_RemoteDisplay_ESP32-{version}.bin"
    _verify_file(binary, manifest.get("firmware"), filename)
    print(f"PASS: RemoteDisplay ESP32 {version} firmware and SHA-256 manifest")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--scope", choices=("main", "remote", "all"), default="all")
    p.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    p.add_argument("--local", action="store_true", help="Verify ignored local OTA catalogue")
    opts = p.parse_args()
    root = opts.root.resolve()
    if opts.scope in ("main", "all"):
        path = root / ".pio/local-release/manifest.json" if opts.local else None
        verify_main_manifest(root, manifest_path=path,
                             require_remote=opts.local and opts.scope == "all")
        if opts.local:
            _check((root / "binary/manifest-local.json").read_bytes() == path.read_bytes(),
                   "HTTP local catalogue differs from local release manifest")
    if opts.scope in ("remote", "all"):
        verify_remote_manifest(root)


if __name__ == "__main__":
    main()
