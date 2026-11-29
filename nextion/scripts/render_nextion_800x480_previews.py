#!/usr/bin/env python3
"""Render every 800x480 HMI page using nxwright's actual headless simulator.

Produces native PNGs of the 6.0 reference and updated shared 7.0
plus per-page pixel comparisons. This is a simulator screenshot, not a photograph
of a real display or a replacement for a Nextion physical touch test.
"""
from __future__ import annotations

import argparse
from io import BytesIO
import json
from pathlib import Path
import re
import subprocess
import tempfile
import tomllib

from PIL import Image, ImageChops
from nxwright.mcp_server.headless import HeadlessSimulation


def extract(nxwright: Path, hmi: Path, target: Path) -> None:
    print(f"[PREVIEW] Extracting {hmi.name}", flush=True)
    subprocess.run([str(nxwright), "extract", str(hmi), str(target)], check=True)


def get_pages(source: Path) -> list[str]:
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    pages = app.get("pages", [])
    if not pages or not isinstance(pages, list) or not all(isinstance(p, str) for p in pages):
        raise ValueError(f"{source}: app.toml has no valid pages list")
    return pages


def render_pages(source: Path, output: Path, prefix: str) -> dict[str, Path]:
    output.mkdir(parents=True, exist_ok=True)
    rendered = {}
    for page in get_pages(source):
        if not re.fullmatch(r"[a-zA-Z0-9_-]+", page):
            raise ValueError(f"unsafe page name {page!r}")
        simulator = HeadlessSimulation(source, page=page)
        try:
            screenshot = simulator.screen(picture=True)
            data = screenshot.get("png")
            if screenshot.get("page") != page or not isinstance(data, bytes):
                raise ValueError(f"{page}: no PNG or wrong page from simulator")
            image = Image.open(BytesIO(data))
            image.load()
            if image.size != (800, 480):
                raise ValueError(f"{page}: PNG {image.size} instead of 800x480")
            path = output / f"{prefix}-{page}.png"
            path.write_bytes(data)
            rendered[page] = path
            print(f"[PREVIEW] {path.name}: {image.width}x{image.height}", flush=True)
        finally:
            simulator.stop()
    return rendered


def check_code_unchanged(legacy_source: Path, rebuilt_source: Path, output: Path) -> None:
    """Verify all native events except approved Wi-Fi and dummy-overlap repairs.

    Each exception is explicit: never silently normalize buttons, alarms or
    serial commands.
    """
    before = {p.relative_to(legacy_source): p.read_bytes()
              for p in legacy_source.rglob("*.nx")}
    after = {p.relative_to(rebuilt_source): p.read_bytes()
             for p in rebuilt_source.rglob("*.nx")}
    keys = sorted(set(before) | set(after))
    home = Path("pages/pageHome.nx")
    cfg = Path("pages/pageCfgMenu.nx")
    alarms = Path("pages/pageAlarms.nx")
    differing = [str(key) for key in keys if before.get(key) != after.get(key)]
    permitted = {str(home), str(cfg), str(alarms)}
    if not keys or set(differing) - permitted:
        raise ValueError(f"Native program/page code altered outside approved pages: {differing}")
    # Six obsolete dummy-button directives must be the ONLY differences in
    # these two page event files. Navigation events/printh bytes stay intact.
    removals = {
        cfg: ("  tsw bDummy1,0\n", "  tsw bDummy2,0\n", "  tsw bDummy3,0\n"),
        alarms: ("  tsw bDummy1,0\n", "  tsw bDummy2,0\n", "  vis bDummy3,0\n"),
    }
    for page, commands in removals.items():
        if page not in before or page not in after:
            raise ValueError(f"missing Nextion page event source {page}")
        expected = before[page].decode("utf-8")
        for command in commands:
            if expected.count(command) != 1:
                raise ValueError(f"unexpected original dummy command {page}: {command!r}")
            expected = expected.replace(command, "", 1)
        actual = after[page].decode("utf-8")
        if expected != actual:
            raise ValueError(f"unapproved page event change (not only obsolete dummies): {page}")
        for event in ("on bPrev.up:", "on bNext.up:", "on bBack.up:"):
            if event not in actual:
                raise ValueError(f"navigation event missing from {page}: {event}")
    if home not in before or home not in after:
        raise ValueError("the shared 800x480 pageHome event file is missing")
    old = before[home].decode("utf-8")
    new = after[home].decode("utf-8")
    old_load = "  vis tFConnectState,0\n  vis bUpdateBt,0"
    new_load = (
        "  vis tFConnectState,0\n"
        "  // Reuse the native Home Wi-Fi slot, with live 0..4 RSSI sprites.\n"
        "  // The legacy font glyph stays in the HMI but must not cover the atlas.\n"
        "  vis tWifiState,0\n"
        "  vaPrevStates.val=-1\n"
        "  vis bUpdateBt,0"
    )
    old_start = "    // bit 7\n"
    new_start = "    // Real ESP32 Wi-Fi RSSI level: Home state bits 16..18, 0..4.\n"
    end_marker = "    // bit 9\n"
    if (old_load not in old or new.count(new_load) != 1
            or old.count(old_start) != 1 or new.count(new_start) != 1
            or old.count(end_marker) != 1 or new.count(end_marker) != 1):
        raise ValueError("unrecognized historical or updated Home Wi-Fi contract")
    old_start_idx = old.index(old_start)
    new_start_idx = new.index(new_start)
    old_end_idx = old.index(end_marker, old_start_idx)
    new_end_idx = new.index(end_marker, new_start_idx)
    old_wifi = old[old_start_idx:old_end_idx]
    new_wifi = new[new_start_idx:new_end_idx]
    if ("vis tWifiState,1" not in old_wifi
            or "tWifiState.pco=65535" not in old_wifi
            or "sys0=globals.vaStates.val\n" not in new_wifi
            or "sys0=sys0/65536\n" not in new_wifi
            or "sys0=sys0%8\n" not in new_wifi
            or "sys1=sys0*38\n" not in new_wifi
            or "xpic 430,6,38,40,sys1,0,@pic(picture-0014)\n" not in new_wifi):
        raise ValueError("Home Wi-Fi native RSSI contract mismatch: old=" + repr(old_wifi) + " new=" + repr(new_wifi))
    normalized = new.replace(new_load, old_load)
    normalized = normalized.replace(new_wifi, old_wifi)
    if normalized != old:
        raise ValueError("Home code differs beyond the approved Wi-Fi RSSI change")

    report = {
        "checked_files": len(keys),
        "code_byte_identical": not differing,
        "unrelated_code_byte_identical": True,
        "home_wifi_rssi_change_verified": True,
        "no_overlap_dummy_removal_verified": True,
        "different_files": differing,
        "scope": "all native .nx files: Home Wi-Fi and six obsolete dummy-button commands only",
    }
    (output / "source-code-identity.json").write_text(
        json.dumps(report, indent=2), encoding="utf-8")
    print(f"[SOURCE] PASS: {len(keys)} .nx files; exact Home Wi-Fi + 6 dummy directives only",
          flush=True)


def compare(reference: dict[str, Path], rebuilt: dict[str, Path], output: Path) -> bool:
    if reference.keys() != rebuilt.keys():
        raise ValueError(f"page lists differ: 6.0={list(reference)} 7.0={list(rebuilt)}")
    records = []
    unchanged = True
    for page in reference:
        with Image.open(reference[page]) as a, Image.open(rebuilt[page]) as b:
            a = a.convert("RGB")
            b = b.convert("RGB")
            diff = ImageChops.difference(a, b)
            different = diff.getbbox() is not None
            bounds = diff.getbbox()
            # The deliberate Wi-Fi replacement is inside the existing 38x40
            # icon slot. Every other pixel and all other pages must match 6.0.
            wifi_only = page == "pageHome" and bool(bounds) and (
                430 <= bounds[0] and 6 <= bounds[1]
                and bounds[2] <= 468 and bounds[3] <= 46
            )
            # Removing six inert dummy buttons intentionally restores the
            # original interactive Prev/Next/Back artwork. Allow differences
            # ONLY within the exact former dummy rectangles, pixel by pixel;
            # every pixel outside these zones must match the archived HMI.
            removed_dummy_bounds = {
                "pageCfgMenu": ((281, 401, 351, 476),
                                (449, 401, 519, 476),
                                (16, 241, 86, 316)),
                "pageAlarms": ((281, 401, 351, 476),
                               (449, 401, 519, 476),
                               (18, 253, 88, 328)),
            }
            overlap_only = False
            if page in removed_dummy_bounds and different:
                residual = diff.copy()
                for rect in removed_dummy_bounds[page]:
                    residual.paste((0, 0, 0), rect)
                overlap_only = residual.getbbox() is None
            if different and not (wifi_only or overlap_only):
                unchanged = False
                diff.save(output / f"diff-{page}.png")
            records.append({
                "page": page,
                "reference": reference[page].name,
                "rebuilt": rebuilt[page].name,
                "same_pixels": not different,
                "wifi_slot_only_change": wifi_only,
                "removed_dummy_rectangles_only": overlap_only,
                "difference_bounds": list(bounds) if bounds else None,
            })
            outcome = ("WIFI-ONLY" if wifi_only else
                       "DUMMY-ONLY" if overlap_only else
                       "UNEXPECTED DIFF" if different else "IDENTICAL")
            print(f"[COMPARE] {page}: {outcome}", flush=True)
    result = {"source": "historical shared 6.0.0 HMI",
              "target": "one shared 7.0.0 HMI + two model-specific 7.0.0 TFTs",
              "renderer": "nxwright HeadlessSimulation",
              "size": [800, 480],
              "no_graphical_change_confirmed_in_simulation": all(r["same_pixels"] for r in records),
              "no_unexpected_graphical_change": unchanged,
              "approved_change": "Wi-Fi RSSI slot plus 3 obsolete dummy rectangles on each of pageCfgMenu/pageAlarms",
              "pages": records}
    (output / "comparison.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    (output / "comparison.md").write_text(
        "# Nextion 5/7-inch shared HMI — simulator PNG comparison\n\n"
        "The PNGs come from nxwright's headless simulation of extracted HMI projects "
        "(800×480), not from an actual screen; hardware display/touch validation remains pending.\n\n"
        "| Page | 6.0 vs 7.0 pixels |\n| --- | --- |\n"
        + "".join(f"| {r['page']} | {'identical' if r['same_pixels'] else 'DIFFERENT'} |\n"
                  for r in records)
        + "\n"
        + ("PASS: all pages unchanged except approved Wi-Fi + 6 dummy-button footprints.\n" if unchanged
           else "FAIL: differences outside approved Wi-Fi/dummy regions require review.\n"),
        encoding="utf-8",
    )
    return unchanged


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nxwright", required=True, type=Path)
    parser.add_argument("--legacy-hmi", required=True, type=Path)
    parser.add_argument("--rebuilt-hmi", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="nextion-800x480-preview-") as temporary:
        root = Path(temporary)
        legacy, rebuilt = root / "legacy", root / "rebuilt"
        extract(args.nxwright, args.legacy_hmi.resolve(), legacy)
        extract(args.nxwright, args.rebuilt_hmi.resolve(), rebuilt)
        check_code_unchanged(legacy, rebuilt, args.output)
        before = render_pages(legacy, args.output / "6.0.0", "6.0.0")
        after = render_pages(rebuilt, args.output / "7.0.0", "7.0.0")
        if not compare(before, after, args.output):
            parser.exit(2, "ERROR: unexpected PNG differences; do not promote 7.0 to dev or OTA\n")


if __name__ == "__main__":
    main()
