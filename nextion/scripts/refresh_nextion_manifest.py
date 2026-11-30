#!/usr/bin/env python3
"""Refresh all three Nextion 7.0.0 TFTs and binary/manifest.json, without ESP32.

Called by pio run -e nextion -t manifest and by the 3.5-inch compile.
The editable 800x480 project is compiled separately for 5-inch/7-inch by
GitHub Actions. Both tested binaries live under nextion/releases/7.0.0/
on the fork's DEV TEST branch, even before physical signoff.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import shutil
import sys


class _ManifestOnlyEnv(dict):
    def __init__(self, project: Path, version: str) -> None:
        super().__init__(CPPDEFINES=[("TFT_FIRMW", f'"{version}"')])
        self.project = project

    def subst(self, value: str) -> str:
        # Never register real ESP32 build or SPIFFS hooks.
        return {
            "$PROJECT_DIR": str(self.project),
            "$PIOENV": "nextion-manifest-only",
        }.get(value, value)

    def AddPostAction(self, *args, **kwargs) -> None:
        pass


def _sha256(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default="7.0.0",
                        help="Nextion version (default: 7.0.0)")
    parser.add_argument("--tft-source", type=Path,
                        help="Compiled local 3.5-inch TFT overriding its tracked release")
    parser.add_argument("--large-tft-dir", type=Path,
                        help="Freshly compiled model-specific 5/7-inch TFT pair")
    args = parser.parse_args()
    if args.version != "7.0.0":
        parser.error("this helper is restricted to Nextion 7.0.0")

    root = Path(__file__).resolve().parents[2]
    exporter = root / "scripts/export_binaries.py"
    release_dir = root / "nextion/releases" / args.version
    binary_dir = root / "binary"
    small = f"FlowIO_Nextion_NX4832K035_011-{args.version}.tft"
    local_tft = root / ".pio/nextion-output" / small
    source = args.tft_source or (local_tft if local_tft.is_file()
                                 else release_dir / small)
    if not source.is_file() or source.stat().st_size < 4096:
        parser.error(f"missing or suspiciously small TFT: {source}")
    if not exporter.is_file():
        parser.error(f"missing export script: {exporter}")

    expected = {
        "NX4832K035_011": small,
        "NX8048P050_011": f"FlowIO_Nextion_NX8048P050_011-{args.version}.tft",
        "NX8048P070_011": f"FlowIO_Nextion_NX8048P070_011-{args.version}.tft",
    }
    sources = {model: (source if model == "NX4832K035_011" else release_dir / name)
               for model, name in expected.items()}
    if args.large_tft_dir is not None:
        from build_nextion_800x480 import validate_tft
        for model in ("NX8048P050_011", "NX8048P070_011"):
            candidate = args.large_tft_dir / expected[model]
            validate_tft(candidate, model)
            sources[model] = candidate
    missing = [name for name in expected.values() if not (release_dir / name).is_file()]
    if missing:
        parser.error("the DEV release lacks HMI/TFT for one or more screens: "
                     + ", ".join(missing))

    binary_dir.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(root / "scripts"))
    exporter_functions = runpy.run_path(
        str(exporter),
        init_globals={"Import": lambda _name: None,
                      "env": _ManifestOnlyEnv(root, args.version)},
    )
    # Copies 3.5, 5 and 7 (enforcing model ID and SHA-256), then builds manifest.
    exporter_functions["_export_nextion_release"]()
    # Export all verified local TFTs as a unit, then rebuild the manifest.
    # The tracked releases remain unchanged in both modes.
    changed = False
    for model, name in expected.items():
        chosen = sources[model]
        destination = binary_dir / name
        if not destination.is_file() or _sha256(destination) != _sha256(chosen):
            temporary = destination.with_name(name + '.nextion-tmp')
            try:
                shutil.copy2(chosen, temporary)
                os.replace(temporary, destination)
            finally:
                temporary.unlink(missing_ok=True)
            changed = True
        if _sha256(destination) != _sha256(chosen):
            raise RuntimeError(f'Nextion copy verification failed for {model}')
    if changed:
        exporter_functions['_update_manifest']()

    payload = json.loads((binary_dir / "manifest.json").read_text(encoding="utf-8"))
    all_entries = payload.get("artifacts", {}).get("nextion", [])
    entries = [e for e in all_entries if e.get("version") == args.version]
    if len(entries) != 3:
        raise RuntimeError(f"Nextion V7 manifest needs 3 models, found {len(entries)}")
    if set(e.get("display_compatibility") for e in entries) != set(expected):
        raise RuntimeError("Nextion V7 manifest model set does not match all 3 screens")
    for entry in entries:
        model = entry["display_compatibility"]
        name = expected[model]
        file = binary_dir / name
        original = sources[model]
        if not file.is_file() or entry.get("path") != name:
            raise RuntimeError(f"Nextion model {model}: missing expected TFT file")
        if (entry.get("size") != file.stat().st_size
                or entry.get("sha256") != _sha256(file)
                or _sha256(file) != _sha256(original)
                or entry.get("target") != "nextion"
                or entry.get("kind") != "nextion-tft"):
            raise RuntimeError(f"Nextion model {model}: mismatched size/SHA/manifest")
        if file.stat().st_size > 6 * 1024 * 1024:
            raise RuntimeError(f"Nextion TFT exceeds 6 MiB PSRAM staging limit: {name}")
        print(f"OK: {model} V7 -> binary/{name} ({file.stat().st_size} bytes)")
    # The Nextion-only build must not overwrite/erase Flow.io and SPIFFS
    # entries when their images are already available.
    if (binary_dir / "release.json").is_file():
        sys.path.insert(0, str(root / "scripts"))
        from verify_release_manifests import verify_main_manifest
        verify_main_manifest(root)
    else:
        print("NOTE: Nextion-only checkout has no Flow.io image; build Flow.io before publishing OTA manifest.")
    print("OK: 3.5-inch, 5-inch and 7-inch V7 TFTs + binary/manifest.json verified.")
    print("The 5-inch/7-inch DEV files are for testing; physical signoff remains separate.")
    print("No ESP32/SPIFFS compile; paired OTA release ZIP remains unchanged.")
    print("If using a separate HTTP server, publish all three TFTs and manifest.json together.")


if __name__ == "__main__":
    main()
