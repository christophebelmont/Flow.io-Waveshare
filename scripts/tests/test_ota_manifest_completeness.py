#!/usr/bin/env python3
"""Positive and failure-mode tests for both OTA manifest schemas."""
from __future__ import annotations

import copy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from verify_release_manifests import verify_main_manifest, verify_remote_manifest

MAIN = "2026.11.1"
TFT = "7.0.0"
REMOTE = "0.7.2"
MODELS = ("NX4832K035_011", "NX8048P050_011", "NX8048P070_011")


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data), encoding="utf-8")


def entry(folder, name, data, **kw):
    (folder / name).write_bytes(data)
    return {
        "path": name,
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        **kw,
    }


def fixtures(root):
    (root / "platformio.ini").write_text(
        "[common]\nfirmware_version = '\"2026.11.1\"'\n"
        "nextion_firmware_version = '\"7.0.0\"'\n", encoding="utf-8"
    )
    folder = root / "binary"
    folder.mkdir()
    fwname, fsname = f"flowios3-{MAIN}.bin", f"flowios3-spiffs-{MAIN}.bin"
    fw = entry(folder, fwname, b"firmware-esp32s3",
               version=MAIN, kind="esp32-firmware", target="flowios3",
               route="/fwupdate/waveshare")
    fs = entry(folder, fsname, b"filesystem-spiffs",
               version=MAIN, kind="esp32-spiffs", target="spiffs",
               route="/fwupdate/spiffs")
    tfts = []
    for model in MODELS:
        name = f"FlowIO_Nextion_{model}-{TFT}.tft"
        tfts.append(entry(folder, name, (model + " firmware").encode(),
                  version=TFT, kind="nextion-tft", target="nextion",
                  route="/fwupdate/nextion", display_compatibility=model))
    manifest = {
        "schema": "flowio.firmware-manifest.v2",
        "artifacts": {"flowios3": [fw], "spiffs": [fs], "nextion": tfts},
    }
    save(folder / "manifest.json", manifest)
    release = {
        "version": MAIN, "hardware": "WaveshareESP32S3",
        "firmware": {"file": fwname, "size": fw["size"], "sha256": fw["sha256"]},
        "filesystem": {"file": fsname, "size": fs["size"], "sha256": fs["sha256"]},
    }
    save(folder / "release.json", release)
    save(folder / f"flowio-release-{MAIN}.json", release)
    with zipfile.ZipFile(folder / f"flowio-{MAIN}.zip", "w") as archive:
        z = copy.deepcopy(release)
        z["firmware"]["file"] = "firmware.bin"
        z["filesystem"]["file"] = "spiffs.bin"
        archive.writestr("manifest.json", json.dumps(z))
        archive.writestr("firmware.bin", (folder / fwname).read_bytes())
        archive.writestr("spiffs.bin", (folder / fsname).read_bytes())

    remote = root / "NextionRemoteDisplay" / "binary"
    remote.mkdir(parents=True)
    name = f"FlowIO_RemoteDisplay_ESP32-{REMOTE}.bin"
    rf = entry(remote, name, b"firmware-esp32-classic")
    remote_manifest = {
        "schema": "flowio.remote-display.firmware.v1",
        "product": "Flow.io RemoteDisplay",
        "target": "esp32doit-devkit-v1",
        "version": REMOTE,
        "firmware": {"file": name, "size": rf["size"], "sha256": rf["sha256"]},
    }
    save(remote / "manifest.json", remote_manifest)
    return manifest, remote_manifest


def must_fail(check, label):
    try:
        check()
    except RuntimeError as err:
        print(f"PASS: rejected {label}: {err}")
        return
    raise AssertionError(f"Incorrectly accepted: {label}")


with tempfile.TemporaryDirectory(prefix="flowio-manifest-regression-") as directory:
    root = Path(directory)
    main, remote = fixtures(root)
    verify_main_manifest(root)
    verify_remote_manifest(root)

    # Remote must not require the main manifest on a new standalone build.
    (root / "binary" / "manifest.json").unlink()
    verify_remote_manifest(root)

    for name, change in (
        ("missing Flow.io", lambda m: m["artifacts"].pop("flowios3")),
        ("missing SPIFFS", lambda m: m["artifacts"].pop("spiffs")),
        ("missing Nextion", lambda m: m["artifacts"].pop("nextion")),
        ("missing 7-inch TFT", lambda m: m["artifacts"]["nextion"].pop()),
        ("bad TFT SHA-256", lambda m: m["artifacts"]["nextion"][0].update(sha256="0" * 64)),
    ):
        candidate = copy.deepcopy(main)
        change(candidate)
        save(root / "binary" / "manifest.json", candidate)
        must_fail(lambda: verify_main_manifest(root), name)

    remote_bad = copy.deepcopy(remote)
    remote_bad["firmware"]["sha256"] = "0" * 64
    save(root / "NextionRemoteDisplay" / "binary" / "manifest.json", remote_bad)
    must_fail(lambda: verify_remote_manifest(root), "remote firmware SHA mismatch")

print("PASS: OTA manifests never accept missing artifacts or mismatched checksums")
