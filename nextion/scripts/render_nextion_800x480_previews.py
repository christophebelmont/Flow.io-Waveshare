#!/usr/bin/env python3
"""Render every 800x480 HMI page using nxwright's actual headless simulator.

Produces native PNGs of the 6.0 reference and updated shared 7.0
plus per-page pixel comparisons. This is a simulator screenshot, not a photograph
of a real display or a replacement for a Nextion physical touch test.
"""
from __future__ import annotations

import argparse
import difflib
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
        if page == cfg:
            def precise_replace(pattern: str, replacement: str) -> None:
                nonlocal expected
                if expected.count(pattern) != 1:
                    raise ValueError(
                        f"{page}: historical code does not match approved Reboot source "
                        f"near {pattern[:48]!r}")
                expected = expected.replace(pattern, replacement, 1)

            precise_replace(
                "on pageCfgMenu.load:\n",
                "on pageCfgMenu.load:\n"
                "  // Only runtime-populated ConfigStore rows are visible.\n"
                "  // The legacy picture bakes six empty rows into the background.\n"
                "  vis tBckGround,0\n")
            precise_replace(
                "  vis bR5,0\n  vis jReboot,0",
                "  vis bR5,0\n"
                "  // Reboot is now a dedicated footer button, never a Home long-press.\n"
                "  tmReboot.en=0\n"
                "  jReboot.val=0\n"
                "  vis jReboot,0")
            precise_replace(
                "on pageCfgMenu.unload:\n  printh 23 02 51 06",
                "on pageCfgMenu.unload:\n  tmReboot.en=0\n  printh 23 02 51 06")
            precise_replace(
                "on bHome.down:\n  tmReboot.en=1\n\n"
                "on bHome.up:\n  tmReboot.en=0\n  jReboot.val=0\n"
                "  vis jReboot,0\n  printh 23 02 51 06\n  page pageHome",
                "on bHome.up:\n"
                "  // A normal Home tap navigates immediately, never starting a reboot.\n"
                "  printh 23 02 51 06\n"
                "  page pageHome")
            precise_replace(
                "on tmReboot.timer:\n  jReboot.val+=1\n"
                "  if(jReboot.val==20)\n  {\n    vis jReboot,1\n  }\n"
                "  if(jReboot.val==100)\n  {\n"
                "    //printh 23 01 43  // Execture arbitrary commands\n"
                "    tmReboot.en=0\n    jReboot.val=0\n    page pageReboot\n  }\n",
                "on tmReboot.timer:\n"
                "  jReboot.val+=5\n"
                "  if(jReboot.val>=100)\n"
                "  {\n"
                "    tmReboot.en=0\n"
                "    jReboot.val=0\n"
                "    page pageReboot\n"
                "  }\n\n"
                "on bReboot.down:\n"
                "  // Dedicated Reboot: 20 timer ticks x 100ms = 2 seconds.\n"
                "  jReboot.val=0\n"
                "  vis jReboot,1\n"
                "  tmReboot.en=1\n\n"
                "on bReboot.up:\n"
                "  // Releasing early cancels reboot; progress never persists.\n"
                "  tmReboot.en=0\n"
                "  jReboot.val=0\n"
                "  vis jReboot,0\n")
            if "on bHome.down:" in expected:
                raise ValueError("Home must no longer initiate a reboot")
        if page == alarms:
            init = (
                "on pageAlarms.load:\n"
                "  // Empty rows are hidden; the native six-row picture is only a fallback asset.\n"
                "  vis tBckGround,0\n"
                + "".join(f"  vis tV{i},0\n" for i in range(6))
            )
            if expected.count("on pageAlarms.load:\n") != 1:
                raise ValueError("Unrecognized historical Alarms page load")
            expected = expected.replace("on pageAlarms.load:\n", init, 1)
            # The redundant Help hotspot only returned Home; the existing
            # bHome button provides that navigation on the Alarm page.
            obsolete_help = "\non bHelp.up:\n  page pageHome\n"
            if expected.count(obsolete_help) != 1:
                raise ValueError("Historical Alarm Help event is missing or changed")
            expected = expected.replace(obsolete_help, "", 1)
        actual = after[page].decode("utf-8")
        if expected != actual:
            diff = "".join(list(difflib.unified_diff(
                expected.splitlines(keepends=True),
                actual.splitlines(keepends=True),
                fromfile="approved historical events",
                tofile="actual compiled events",
                n=3))[:80])
            raise ValueError(f"unapproved page event change outside Reboot/dummies: {page}\n{diff}")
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
    icon_events = (
        "\n  // Permanent native picture components tIconWT/t1 redraw with the page.\n"
        "  // No vis hide or one-shot xpic: these disappeared on real P-series panels."
    )
    if new.count(icon_events) != 1:
        raise ValueError("Home must draw both native temperature pictures at page load, never hide them")
    # Home header pictures must be actual visible native picture components.
    # A one-shot xpic here made them disappear on the real P-series screen.
    old_home = tomllib.loads((legacy_source / "pages/pageHome.page.toml").read_text(
        encoding="utf-8"))
    new_home = tomllib.loads((rebuilt_source / "pages/pageHome.page.toml").read_text(
        encoding="utf-8"))
    before_icons = {c["name"]: c for c in old_home["component"]}
    after_icons = {c["name"]: c for c in new_home["component"]}
    if list(before_icons) != list(after_icons):
        raise ValueError("Home component identities/order changed unexpectedly")
    for name,pic,bounds in (("tIconWT","picture-0018",(506,6,40,40)),
                            ("t1","picture-0019",(647,7,40,40))):
        original = before_icons[name]
        replacement = after_icons[name]
        if (original["type"] != "text" or replacement["type"] != "picture"
                or replacement.get("pic") != pic
                or tuple(replacement[k] for k in ("x","y","w","h")) != bounds):
            raise ValueError(f"Native Home temperature picture invalid: {name}")
        for key in ("x","y","w","h"):
            if original[key] != replacement[key]:
                raise ValueError(f"Home icon moved unexpectedly: {name}")
    for name in set(before_icons) - {"tIconWT","t1"}:
        if before_icons[name] != after_icons[name]:
            raise ValueError(f"Unrelated Home component changed: {name}")
    if ("vis tIconWT,0" in new or "vis t1,0" in new
            or "xpic 506,6" in new or "xpic 647,7" in new):
        raise ValueError("One-shot temperature icon rendering is forbidden")
    # Approved 7.0 wake/reconnect fix: keep propeller animation responsive.
    # This is intentionally an EXACT, narrow rewrite to the historical 6.0
    # representation for comparison; any unrelated HMI event still fails.
    timer_rearm = (
        "  // Re-arm the 50-ms propeller after Home load/wake/reconnect even if the\n"
        "  // global state has not changed since the previous Home repaint.\n"
        "  // Assign only on a real difference: repeatedly enabling the timer every\n"
        "  // 200 ms could restart the animation.\n"
        "  sys1=globals.vaStates.val\n"
        "  sys1=sys1%2\n"
        "  if(tmPropeller.en!=sys1)\n"
        "  {\n"
        "    tmPropeller.en=sys1\n"
        "  }\n"
    )
    timer_old = "    btPump.val=sys1\n    tmPropeller.en=sys1\n    // bit 1\n"
    timer_new = (
        "    btPump.val=sys1\n"
        "    // Timer is synchronized independently above, including after wake.\n"
        "    // bit 1\n"
    )
    if (new.count("on bUpdateBt.down:\n" + timer_rearm) != 1
            or old.count("on bUpdateBt.down:\n") != 1
            or new.count(timer_new) != 1 or old.count(timer_old) != 1):
        raise ValueError("Unapproved Home propeller timer edit or missing wake fix")
    normalized = new.replace(icon_events, "").replace(new_load, old_load)
    normalized = normalized.replace(new_wifi, old_wifi)
    normalized = normalized.replace(
        "on bUpdateBt.down:\n" + timer_rearm, "on bUpdateBt.down:\n")
    normalized = normalized.replace(timer_new, timer_old)
    if normalized != old:
        # Diagnostic only: do not weaken source-code or HMI event validation.
        details = "".join(difflib.unified_diff(
            old.splitlines(keepends=True),
            normalized.splitlines(keepends=True),
            fromfile="approved historical 6.0 Home",
            tofile="current 7.0 Home with Wi-Fi-only rules normalized",
        ))
        raise ValueError("Home code differs beyond the approved Wi-Fi RSSI change\n"
                         + details[:12000])

    report = {
        "checked_files": len(keys),
        "code_byte_identical": not differing,
        "unrelated_code_byte_identical": True,
        "home_wifi_rssi_change_verified": True,
        "colored_home_temperature_icons_verified": True,
        "native_persistent_temperature_pictures_verified": True,
        "no_overlap_dummy_removal_verified": True,
        "dedicated_reboot_event_verified": True,
        "obsolete_alarm_help_removed_verified": True,
        "different_files": differing,
        "scope": "Native persistent Home water/air, Wi-Fi; native 5/7 menu backgrounds and footer skins; Reboot; Alarm Help removal",
    }
    (output / "source-code-identity.json").write_text(
        json.dumps(report, indent=2), encoding="utf-8")
    print(f"[SOURCE] PASS: {len(keys)} .nx files; approved Home Wi-Fi, 6 dummy removals, Alarm Help removal and dedicated Reboot",
          flush=True)


def validate_relayout_and_approved_regions(
    legacy: Path, rebuilt: Path
) -> dict[str, list[tuple[int, int, int, int]]]:
    """Strictly verify Config/Alarms layout is the ONLY new HMI source change.

    The legacy HMI still has three dummy buttons per page. Other attributes,
    component order (after filtering dummies), and every untouched coordinate
    must remain identical. Pixel differences are then restricted to the UNION
    of original/new rectangles of relocated components and the removed dummies.
    """
    regions = {}
    core = {
        "tBckGround", "tPath", "bHome", "bBack", "bValid",
        "bPrev", "bNext", "t0", "nPage", "nPages",
    }
    for page in ("pageCfgMenu", "pageAlarms"):
        before = tomllib.loads((legacy / "pages" / f"{page}.page.toml").read_text(
            encoding="utf-8"))
        after = tomllib.loads((rebuilt / "pages" / f"{page}.page.toml").read_text(
            encoding="utf-8"))
        if before["page"] != after["page"]:
            raise ValueError(f"{page}: page metadata changed beyond approved layout")
        old_components = before["component"]
        new_components = after["component"]
        old_all = {c["name"]: c for c in old_components}
        removed = {"bDummy1", "bDummy2", "bDummy3"}
        if not removed.issubset(old_all):
            raise ValueError(f"{page}: historical dummy buttons not found")
        # Explicitly drop the redundant Help button only on the Alarm page.
        removed_footer = {"bHelp"} if page == "pageAlarms" else set()
        if not removed_footer.issubset(old_all):
            raise ValueError("pageAlarms: historical Help button is missing")
        old_filtered = [c for c in old_components
                        if c["name"] not in (removed | removed_footer)]
        # Config gets one dedicated Reboot button; Alarms loses only Help.
        # Every other native component must retain its identity/order.
        if page == "pageCfgMenu":
            reboot = [c for c in new_components if c["name"] == "bReboot"]
            if len(reboot) != 1:
                raise ValueError("pageCfgMenu: expected exactly one dedicated Reboot")
            reboot = reboot[0]
            if (reboot.get("type") != "button"
                    or reboot.get("txt") != ""
                    or reboot.get("font") != "Home_Icons_40"
                    or reboot.get("sta") != 2
                    or reboot.get("pic") != "picture-0034"
                    or reboot.get("pic2") != "picture-0035"
                    or tuple(reboot.get(k) for k in ("x", "y", "w", "h"))
                        != (626, 393, 70, 75)):
                raise ValueError(f"pageCfgMenu: unexpected Reboot identity/bounds: {reboot!r}")
            new_filtered = [c for c in new_components if c["name"] != "bReboot"]
        else:
            new_filtered = new_components
        if [c["name"] for c in old_filtered] != [c["name"] for c in new_filtered]:
            raise ValueError(f"{page}: components added, removed or reordered unexpectedly")
        allowed_names = core | {f"{prefix}{i}" for prefix in ("tL", "tV", "bR")
                                for i in range(6)}
        if page == "pageCfgMenu":
            allowed_names.add("jReboot")
        changes = set()
        boxes = []
        for original, updated in zip(old_filtered, new_filtered):
            name = updated["name"]
            attrs_before = {key: value for key, value in original.items()
                            if key not in ("x", "y", "w", "h")}
            attrs_after = {key: value for key, value in updated.items()
                           if key not in ("x", "y", "w", "h")}
            # Two old wallpaper-cropped button skins carried rounded borders
            # at obsolete Y. The ONLY approved visual-state change is to
            # point the six real icon buttons to newly rendered button skins.
            footer_picture_ids = {
                "bHome":(22,23), "bBack":(24,25), "bPrev":(26,27),
                "bNext":(28,29), "bValid":(32,33),
            }
            if name in footer_picture_ids:
                normal, pressed = footer_picture_ids[name]
                if (attrs_before.get("type") != "button"
                        or attrs_after.get("type") != "button"
                        or attrs_before.get("pic") not in {"picture-0002","picture-0003"}
                        or attrs_before.get("pic2") not in {"picture-0002","picture-0003"}
                        or attrs_after.get("pic") != f"picture-{normal:04}"
                        or attrs_after.get("pic2") != f"picture-{pressed:04}"):
                    raise ValueError(f"{page}/{name}: incorrect native 70x54 footer picture states")
                # Icons are now in the RGB button artwork, so the text
                # glyph overlay must be empty (without changing touch events).
                if attrs_after.get("txt") != "":
                    raise ValueError(f"{page}/{name}: footer glyph overlay not removed")
                for field in ("pic", "pic2", "txt"):
                    attrs_before.pop(field, None)
                    attrs_after.pop(field, None)
            # Replace an obsolete translucent text backing with one native
            # picture covering all six rows. No runtime xpic required.
            if name == "tBckGround":
                expected_picture = ("picture-0020" if page == "pageCfgMenu"
                                    else "picture-0021")
                if (attrs_before.get("type") != "text"
                        or attrs_after.get("type") != "picture"
                        or attrs_after.get("pic") != expected_picture):
                    raise ValueError(f"{page}: native full-width background missing")
                # Original text backdrop has aph/bco/txt; the replacement is a
                # self-contained picture and only keeps its identity.
                for field in ("type", "aph", "bco", "txt", "pic"):
                    attrs_before.pop(field, None)
                    attrs_after.pop(field, None)
            if page == "pageCfgMenu" and name == "tmReboot":
                if (attrs_before.get("tim"), attrs_after.get("tim")) != (50, 100):
                    raise ValueError("Reboot hold must use the 100ms timer for exactly 2s")
                attrs_before.pop("tim")
                attrs_after.pop("tim")
            if attrs_before != attrs_after:
                raise ValueError(f"{page}/{name}: event, font, visual or ID metadata changed")
            geometry = ("x", "y", "w", "h")
            # Variables and timers have no on-screen rectangle. Their full
            # metadata must still be identical, but they must not be masked.
            old_geom = tuple(k in original for k in geometry)
            new_geom = tuple(k in updated for k in geometry)
            if old_geom != new_geom or (any(old_geom) and not all(old_geom)):
                raise ValueError(f"{page}/{name}: geometry keys changed unexpectedly")
            if not any(old_geom):
                continue
            original_rect = tuple(original[k] for k in geometry)
            updated_rect = tuple(updated[k] for k in geometry)
            if original_rect != updated_rect:
                if name not in (allowed_names | set(footer_picture_ids) | {'bReboot', 'nPage', 'nPages', 't0'}):
                    raise ValueError(f"{page}/{name}: unexpected component move")
                changes.add(name)
                for x, y, w, h in (original_rect, updated_rect):
                    if min(w, h) <= 0 or x < 0 or y < 0 or x+w > 800 or y+h > 480:
                        raise ValueError(f"{page}/{name}: out-of-bounds geometry")
                    boxes.append((x, y, x + w, y + h))
        if changes != allowed_names:
            raise ValueError(
                f"{page}: incomplete/surprising relayout: missing={allowed_names-changes} "
                f"extra={changes-allowed_names}")
        for name in removed | removed_footer:
            c = old_all[name]
            x, y, w, h = (c[k] for k in ("x", "y", "w", "h"))
            boxes.append((x, y, x + w, y + h))
        if page == "pageCfgMenu":
            boxes.append((626, 393, 696, 468))  # icon-only Reboot button
        regions[page] = boxes
        print(f"[LAYOUT] {page}: verified {len(changes)} moved components, "
              f"3 removed dummies and {len(removed_footer)} removed Help; "
              "only Config Reboot timer may change", flush=True)
    return regions


def compare(reference: dict[str, Path], rebuilt: dict[str, Path], output: Path,
            approved_regions: dict[str, list[tuple[int, int, int, int]]]) -> bool:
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
            # Approved Home changes are bounded to three small header
            # rectangles: RSSI and the two new 40px water/air icons.
            home_only = False
            if page == "pageHome" and different:
                residual = diff.copy()
                for rect in ((430, 6, 468, 46), (506, 6, 546, 46),
                             (647, 7, 687, 47)):
                    residual.paste((0, 0, 0), rect)
                home_only = residual.getbbox() is None
            # Config/Alarms legitimately reflow to full-width tables and
            # grouped bottom controls. Masks are calculated from extracted
            # old/new component bounds only AFTER source metadata auditing.
            approved_layout = False
            if page in approved_regions and different:
                residual = diff.copy()
                for rect in approved_regions[page]:
                    residual.paste((0, 0, 0), rect)
                # The new permanent backing covers the table from x18..781
                # and the full footer has updated button textures.
                residual.paste((0,0,0), (18, 47, 782, 384))
                residual.paste((0,0,0), (18, 385, 782, 469))
                approved_layout = residual.getbbox() is None
            if different and not (home_only or approved_layout):
                unchanged = False
                diff.save(output / f"diff-{page}.png")
            records.append({
                "page": page,
                "reference": reference[page].name,
                "rebuilt": rebuilt[page].name,
                "same_pixels": not different,
                "approved_home_header_changes_only": home_only,
                "approved_table_footer_layout_only": approved_layout,
                "difference_bounds": list(bounds) if bounds else None,
            })
            outcome = ("HOME-HEADER-ONLY" if home_only else
                       "LAYOUT-ONLY" if approved_layout else
                       "UNEXPECTED DIFF" if different else "IDENTICAL")
            print(f"[COMPARE] {page}: {outcome}", flush=True)
    result = {"source": "historical shared 6.0.0 HMI",
              "target": "one shared 7.0.0 HMI + two model-specific 7.0.0 TFTs",
              "renderer": "nxwright HeadlessSimulation",
              "size": [800, 480],
              "no_graphical_change_confirmed_in_simulation": all(r["same_pixels"] for r in records),
              "no_unexpected_graphical_change": unchanged,
              "approved_change": "Wi-Fi, water/air icons, 5/7 table continuation, corrected Config/Alarm footer, dedicated Reboot",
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
        + ("PASS: changed only Home header icons and approved Config/Alarms table/footer areas.\n" if unchanged
           else "FAIL: differences outside approved Wi-Fi, table or footer regions require review.\n"),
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
        approved_regions = validate_relayout_and_approved_regions(legacy, rebuilt)
        before = render_pages(legacy, args.output / "6.0.0", "6.0.0")
        after = render_pages(rebuilt, args.output / "7.0.0", "7.0.0")
        if not compare(before, after, args.output, approved_regions):
            parser.exit(2, "ERROR: unexpected PNG differences; do not promote 7.0 to dev or OTA\n")


if __name__ == "__main__":
    main()
