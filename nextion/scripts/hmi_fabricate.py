#!/usr/bin/env python3
"""Rebuild an HMI from an edited extraction, prove its scope, compile its TFTs.

The published HMI stays the reference: it is extracted again here and every
page, font or picture that was not declared must be identical, in source and in
rendered pixels. Nothing is written outside --output. No approval is implied.

  nxwright extract MASTER.HMI design        # then edit design/
  python hmi_fabricate.py --master MASTER.HMI --design design \\
         --new-page pageCalib --edited-page pageCfgMenu --output out
"""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from hmi_reference_preview import compare, inventory, render
from nextion_tft_selection import validate_tft

# The 5-inch master also serves the 7-inch screen, compiled separately.
TARGETS = {
    "NX4832K035_011": {"NX4832K035_011": "NX4832K035"},
    "NX8048P050_011": {"NX8048P050_011": "NX8048P050", "NX8048P070_011": "NX8048P070"},
}


def check_scope(before: Path, after: Path, new: set[str], edited: set[str], emptied: set[str]) -> None:
    """Existing resources keep their number; only declared pages may differ."""
    old, now = inventory(before), inventory(after)
    (_, old_app), (_, new_app) = old.pop("app.toml"), now.pop("app.toml")
    for name in ("pages", "pictures", "fonts"):
        if new_app[name][:len(old_app[name])] != old_app[name]:
            raise SystemExit(f"{name}: existing entries moved, renamed or removed")
    added_pages = set(new_app["pages"][len(old_app["pages"]):])
    if added_pages != new:
        raise SystemExit(f"new pages {sorted(added_pages)} != declared {sorted(new)}")
    for data in (old_app, new_app):
        for name in ("pages", "pictures", "fonts"):
            data.pop(name)
    if old_app != new_app:
        raise SystemExit("device settings changed")
    allowed = {f"pages/{page}{suffix}" for page in edited for suffix in (".nx", ".page.toml")}
    # Unused resources may be emptied; their number stays reserved.
    allowed |= {name for name in old if Path(name).stem in emptied}
    changed = {name for name in old if now.get(name) != old[name]}
    if changed - allowed:
        raise SystemExit(f"out of scope changes: {sorted(changed - allowed)}")
    print(f"[HMI] scope: {len(old) - len(changed)} existing files identical, changed: {sorted(changed)}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--master", type=Path, required=True)
    parser.add_argument("--design", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--new-page", action="append", default=[])
    parser.add_argument("--edited-page", action="append", default=[])
    parser.add_argument("--emptied", action="append", default=[], help="reduced picture or font; every page must render the same")
    parser.add_argument("--identical-page", action="append", default=[], help="edited page that must still render the same pixels")
    args = parser.parse_args()
    master_model = next((m for m in TARGETS if m in args.master.name), None)
    if master_model is None:
        parser.error(f"unknown master HMI: {args.master.name}")
    nx = Path(sys.executable).with_name("nxwright" + Path(sys.executable).suffix)
    run = lambda *command: subprocess.run([str(c) for c in command], check=True, stdout=subprocess.DEVNULL)
    args.output.mkdir(parents=True)  # Never mix two fabrications.
    hmi = args.output / args.master.name
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        run(nx, "check", args.design)
        run(nx, "extract", args.master, tmp / "before")
        run(nx, "build", args.design, hmi)
        # The sources kept in Git come from the HMI, never the other way round.
        source = args.output / "source"
        run(nx, "extract", hmi, source)
        (tmp / "again").mkdir()
        run(nx, "build", source, tmp / "again" / hmi.name)
        run(nx, "extract", tmp / "again" / hmi.name, tmp / "roundtrip")
        compare(source, tmp / "roundtrip")
        check_scope(tmp / "before", source, set(args.new_page), set(args.edited_page) | set(args.identical_page),
                    set(args.emptied))

        render(tmp / "before", tmp / "before-png", master_model)
        render(source, args.output / "previews", master_model)
        for png in sorted((tmp / "before-png").glob("*.png")):
            page = png.stem.removeprefix(master_model + "-").removesuffix("-allON")
            if page not in args.edited_page and png.read_bytes() != (args.output / "previews" / png.name).read_bytes():
                raise SystemExit(f"{page}: rendered pixels changed")

        for model, screen in TARGETS[master_model].items():
            work = tmp / model
            shutil.copytree(source, work)
            run(nx, "device", work, "--screen", screen)
            tft = args.output / args.master.name.replace(master_model, model).replace(".HMI", ".tft")
            run(sys.executable, Path(__file__).with_name("nxwright_p_gauge_compat.py"), "compile", work, tft,
                "--firmware", args.master.with_name(tft.name))
            run(nx, "tft-read", tft)
            validate_tft(tft, model)
            # Flow.io stages the whole TFT in PSRAM and keeps 400 KiB free. The
            # 6 MiB format limit says nothing about the memory really available.
            size, before = tft.stat().st_size, args.master.with_name(tft.name).stat().st_size
            print(f"[HMI] {model}: {size} bytes ({size - before:+}), needs {size + 400 * 1024} bytes of free PSRAM for OTA")
            if size > before:
                print(f"[HMI] WARNING: {model} TFT grew; check the OTA on the real controller before publishing")
    for path in sorted(args.output.glob("FlowIO_*")):
        print(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.stat().st_size:>9}  {path.name}")


if __name__ == "__main__":
    main()
