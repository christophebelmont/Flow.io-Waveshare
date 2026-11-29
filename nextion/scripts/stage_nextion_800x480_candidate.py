#!/usr/bin/env python3
"""Stage validated 800x480 7.0 HMI/TFT candidates; NEVER alter OTA releases.

Called only after the GitHub Actions build passes BOTH TFT checks and all
simulated PNGs, including strict identity of original page/program code.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
MODEL = "NX8048P050_011"
VERSION = "7.0.0"
BASE = ROOT / "nextion" / "tests" / MODEL / VERSION
OUTPUT = ROOT / ".pio" / "nextion-output" / "800x480" / VERSION
SOURCE = ROOT / "nextion" / "tests" / MODEL / VERSION / "source"

FILES = (
    "FlowIO_Nextion_NX8048P050_011-7.0.0.HMI",
    "FlowIO_Nextion_NX8048P050_011-7.0.0.tft",
    "FlowIO_Nextion_NX8048P070_011-7.0.0.tft",
)


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage() -> None:
    report = json.loads((OUTPUT / "previews" / "comparison.json").read_text())
    identity = json.loads((OUTPUT / "previews" / "source-code-identity.json").read_text())
    if not report.get("no_graphical_change_confirmed_in_simulation"):
        raise ValueError("not all simulated pages match the legacy graphics")
    if not identity.get("code_byte_identical"):
        raise ValueError("source page/program code differs from legacy")
    if len(report.get("pages", [])) != 9:
        raise ValueError("expected nine archived HMI pages")
    if not (SOURCE / "app.toml").is_file():
        raise ValueError("missing extracted common source")
    for filename in FILES:
        if not (OUTPUT / filename).is_file():
            raise ValueError(f"missing compiled candidate {filename}")
    # The canonical V7 source is tracked; NEVER replace it with an extracted
    # legacy 6.0 source (which carries the wrong vaVersion.txt).
    if "7.0.0" not in (SOURCE / "app.toml").read_text(encoding="utf-8"):
        raise ValueError("the editable source name does not carry version 7.0.0")
    if 'txt = "7.0.0"' not in (SOURCE / "pages" / "globals.page.toml").read_text(encoding="utf-8"):
        raise ValueError("the editable HMI still reports 6.0.0 in globals.vaVersion")
    candidate = BASE / "candidate"
    candidate.mkdir(parents=True, exist_ok=True)
    for filename in FILES:
        shutil.copyfile(OUTPUT / filename, candidate / filename)
    previews = BASE / "previews"
    previews.mkdir(parents=True, exist_ok=True)
    for page in report["pages"]:
        file = page["rebuilt"]
        shutil.copyfile(OUTPUT / "previews" / VERSION / file, previews / file)
    for filename in ("comparison.json", "comparison.md", "source-code-identity.json"):
        shutil.copyfile(OUTPUT / "previews" / filename, previews / filename)
    hashes = {name: sha(candidate / name) for name in FILES}
    (BASE / "README.md").write_text(
        "# Nextion 5-inch/7-inch shared 800x480 HMI 7.0.0 candidate\n\n"
        "**Not an OTA release. Do not copy to binary/ or the update manifest "
        "until both physical screen models are validated.**\n\n"
        "The source was extracted from the archived common 6.0.0 HMI unchanged. "
        "The project has one editable source/, one 5-inch TFT and one "
        "7-inch TFT under candidate/.\n\n"
        "All nine preview images under previews/ are actual nxwright "
        "headless simulations at 800x480 and were pixel-identical to 6.0.0. "
        "The complete set of 10 Nextion .nx program/event files was "
        "byte-identical to 6.0.0. TFT checksum, resolution and hardware model "
        "checks passed in GitHub Actions.\n\n"
        "**A real-device test is still required** for power-on, sleep/wake, "
        "touch, gauge changes, UART local and UDP RemoteDisplay. "
        "The nxwright P-series gauge pco2 compatibility shim preserves "
        "legacy dynamic colour assignments.\n\n"
        "## SHA-256\n\n"
        + "".join(f"- {name}: {digest}\n" for name, digest in hashes.items()),
        encoding="utf-8",
    )
    print(f"[CANDIDATE] Staged {BASE.relative_to(ROOT)}", flush=True)
    for name in FILES:
        print(f"[CANDIDATE] {name}: {hashes[name]}", flush=True)
    print("[CANDIDATE] No release/manifest/binary files touched.", flush=True)


if __name__ == "__main__":
    try:
        stage()
    except (OSError, ValueError, KeyError) as error:
        sys.exit(f"ERROR: {error}")
