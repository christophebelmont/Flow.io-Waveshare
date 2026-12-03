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

from nextion_tft_selection import selected_nextion_sources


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
                        help="Explicit directory containing both freshly compiled 800x480 TFTs")
    parser.add_argument("--local-only", action="store_true",
                        help="Check/copy the three existing TFTs without updating Git manifest")
    args = parser.parse_args()
    if args.version != "7.0.0":
        parser.error("this helper is restricted to Nextion 7.0.0")

    root = Path(__file__).resolve().parents[2]
    exporter = root / "scripts/export_binaries.py"
    release_dir = root / "nextion/releases" / args.version
    binary_dir = root / "binary"
    small = f"FlowIO_Nextion_NX4832K035_011-{args.version}.tft"
    # Only the orchestrator can attest local output fingerprints.
    # Direct calls without overrides must consistently export tracked releases.
    source = args.tft_source or release_dir / small
    if not source.is_file() or source.stat().st_size < 4096:
        parser.error(f"missing or suspiciously small TFT: {source}")
    if not exporter.is_file():
        parser.error(f"missing export script: {exporter}")

    expected = {
        "NX4832K035_011": small,
        "NX8048P050_011": f"FlowIO_Nextion_NX8048P050_011-{args.version}.tft",
        "NX8048P070_011": f"FlowIO_Nextion_NX8048P070_011-{args.version}.tft",
    }
    # Same SHA-pinned source choice as the ESP32 exporter, even when the
    # official HMI build produced newer local 5/7 TFTs. A normal pio nextion
    # compile must NEVER downgrade a selected dual-Home candidate.
    candidates = selected_nextion_sources(root, args.version)
    if candidates and args.large_tft_dir is not None:
        print("[NEXTION manifest] Dual-Home candidate is ACTIVE; ignoring "
              "Origin-only --large-tft-dir build outputs", flush=True)
    originals = {
        model: candidates.get(model,
                    source if model == "NX4832K035_011"
                    else (args.large_tft_dir or release_dir) / name)
        for model, name in expected.items()
    }
    if args.large_tft_dir is not None and not candidates:
        from build_nextion_800x480 import validate_tft, MAX_OTA_BYTES
        for model in ("NX8048P050_011", "NX8048P070_011"):
            info = validate_tft(originals[model], model)
            if info["size"] > MAX_OTA_BYTES:
                raise RuntimeError(f"Nextion TFT exceeds OTA staging limit: {model}")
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
    # Both modes must refresh the real HTTP catalogue, not only diagnostics.
    # --local-only remains accepted for existing PlatformIO commands.
    exporter_functions["_export_nextion_release"]()
    overridden = False
    for model, original in originals.items():
        name = expected[model]
        if original.resolve() == (release_dir / name).resolve():
            continue
        destination = binary_dir / name
        temporary = destination.with_name(destination.name + ".nextion-tmp")
        try:
            shutil.copy2(original, temporary)
            os.replace(temporary, destination)
        finally:
            temporary.unlink(missing_ok=True)
        overridden = True
    if overridden:
        exporter_functions["_update_manifest"]()

    manifest_path = binary_dir / "manifest.json"
    payload = json.loads(manifest_path.read_text(encoding="utf-8"))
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
        original = originals[model]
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
    print("OK: 3.5-inch, 5-inch and 7-inch V7 TFTs + binary/manifest.json verified.")
    print("The 5-inch/7-inch DEV files are for testing; physical signoff remains separate.")
    print("No ESP32/SPIFFS compile; paired OTA release ZIP remains unchanged.")
    print("If using a separate HTTP server, publish all three TFTs and manifest.json together.")


if __name__ == "__main__":
    main()
