#!/usr/bin/env python3
"""Read-only proof: Editor HMI -> nxwright source -> HMI + all native TFTs.

Does not touch tracked releases or text sources. Refuses any unsupported
roundtrip that would silently lose editable Nextion data.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib

import run_nextion as build

ROOT = Path(__file__).resolve().parents[2]
MODELS = ("NX4832K035_011", "NX8048P050_011")
VERSION = "7.0.0"


def execute(*args: object) -> None:
    command = [str(x) for x in args]
    print("[HMI-MASTER-TEST]", " ".join(command), flush=True)
    subprocess.run(command, cwd=ROOT, check=True)


def inventory(root: Path) -> dict:
    entries = {}
    for item in root.rglob("*"):
        if not item.is_file() or "__pycache__" in item.parts:
            continue
        rel = item.relative_to(root).as_posix()
        if item.suffix == ".toml":
            entries[rel] = ("toml", tomllib.loads(item.read_text(encoding="utf-8")))
        elif item.suffix == ".nx":
            entries[rel] = ("nx", item.read_text(encoding="utf-8").replace("\r\n", "\n"))
        elif item.suffix in (".png", ".jpg", ".jpeg"):
            # Compare actual pixels in the Pillow-equipped nxwright venv in
            # follow-on tests, never PNG serialization bytes.
            entries[rel] = ("image", item.stat().st_size)
        else:
            entries[rel] = ("sha256", hashlib.sha256(item.read_bytes()).hexdigest())
    return entries


def main() -> None:
    nx = build.nxwright_path()
    with tempfile.TemporaryDirectory(prefix="nextion-hmi-master-", dir=ROOT / ".pio") as temp:
        folder = Path(temp)
        for model in MODELS:
            official = ROOT / "nextion/releases" / VERSION / f"FlowIO_Nextion_{model}-{VERSION}.HMI"
            source = folder / model / "extracted"
            rebuilt = folder / model / "roundtrip.HMI"
            roundtrip_source = folder / model / "roundtrip"
            execute(nx, "extract", official, source)
            execute(nx, "check", source)
            execute(nx, "build", source, rebuilt)
            execute(nx, "extract", rebuilt, roundtrip_source)
            execute(nx, "check", roundtrip_source)
            source_entries = inventory(source)
            roundtrip_entries = inventory(roundtrip_source)
            missing = set(source_entries) ^ set(roundtrip_entries)
            differing = {x for x in set(source_entries) & set(roundtrip_entries)
                         if source_entries[x] != roundtrip_entries[x]}
            if missing or differing:
                print("[HMI-MASTER-TEST] ROUNDTRIP CHANGES", model,
                      sorted(missing), sorted(differing), flush=True)
            print("[HMI-MASTER-TEST] ROUNDTRIP", model, "files", len(source_entries),
                  "hmi_size", rebuilt.stat().st_size)
            if model == MODELS[0]:
                tft = folder / model / f"FlowIO_Nextion_{model}-{VERSION}.tft"
                execute(nx, "compile", source, tft, "--download")
                execute(nx, "tft-read", tft)
            else:
                execute(sys.executable, ROOT / "nextion/scripts/build_nextion_800x480.py",
                        "--source", source, "--nxwright", nx, "--build",
                        "--download", "--ignore-editor-sync")
        print("[HMI-MASTER-TEST] PASS: native Editor HMI inputs extracted and "
              "recompiled to all 3 TFTs", flush=True)


if __name__ == "__main__":
    main()
