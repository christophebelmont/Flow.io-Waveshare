#!/usr/bin/env python3
"""Stage an experimental 800x480 Anim Home, derived ONLY from the Origin HMI.

Never edit a versioned HMI, nxwright source, release or OTA manifest.
Input must be an nxwright extraction of Christophe's official 5/7-inch HMI.
Output is a separate disposable candidate. This is NOT a release builder.
"""
from __future__ import annotations

import argparse
import hashlib
import math
from pathlib import Path
import re
import shutil
import tomllib

from PIL import Image, ImageDraw, ImageFont
from font_compat import load_font

ROOT = Path(__file__).resolve().parents[2]
MASTER = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0.HMI"
ATLAS_35 = ROOT / "nextion/tests/NX4832K035_011/7.0.0/source/pictures/picture-0003.png"
NAVY = (4, 18, 37)
WHITE = (245, 251, 255)
OUT = (800, 480)
GAUGES = (("pH", 32, 90), ("ORP", 552, 90))
GAUGE_W = 216
PUMP_CX, PUMP_CY = 400, 231
PUMP_CORE_X, PUMP_CORE_Y, PUMP_CORE_SIZE = 370, 201, 60
DOSERS = (("pH", 90, 305), ("ORP", 632, 305))
DOSER_SIZE = (78, 75)
FOOTER = (
    ("Eclairage", 30, "blue"),
    ("Chauffage", 180, "blue"),
    ("Alertes", 330, "green"),
    ("Robot", 480, "blue"),
    ("Reglages", 630, "blue"),
)


def font(size: int, bold: bool = True) -> ImageFont.FreeTypeFont:
    return load_font(size, bold=bold)


def put_center(d: ImageDraw.ImageDraw, text: str, x: int, y: int, size: int,
               color=WHITE) -> None:
    d.text((x, y), text, fill=color, font=font(size), anchor="mm")


def make_background(reference: Image.Image) -> Image.Image:
    """Only real 3.5-inch assets are used for logos, gauges and motor casing."""
    bg = Image.new("RGB", OUT, NAVY)
    d = ImageDraw.Draw(bg)
    d.rectangle((0, 0, 799, 55), fill=(7, 32, 58))
    d.line((10, 55, 790, 55), fill=(11, 155, 201), width=2)
    # Copy the user-approved wave-logo + 'flow.io' unchanged from 3.5 artwork.
    # The approved 3.5-inch wordmark comes from an opaque HMI atlas.
    # Convert only the navy matte to alpha, avoiding a black logo rectangle.
    wordmark = reference.crop((8, 198, 116, 227)).convert("RGB")
    keyed = Image.new("RGBA", wordmark.size)
    for yy in range(wordmark.height):
        for xx in range(wordmark.width):
            rgb = wordmark.getpixel((xx, yy))
            delta = max(abs(rgb[i] - NAVY[i]) for i in range(3))
            keyed.putpixel((xx, yy), (*rgb, min(255, delta * 8)))
    keyed = keyed.resize((153, 41), Image.Resampling.LANCZOS)
    bg.paste(keyed, (17, 7), keyed)
    # Header native text fields are drawn dynamically by Nextion (no sample values).
    for kind, x, y in GAUGES:
        left = 0 if kind == "pH" else 190
        dial = reference.crop((left, 0, left + 190, 190))
        bg.paste(dial.resize((GAUGE_W, GAUGE_W), Image.Resampling.LANCZOS), (x, y))
    # Approved pump chassis is a crop of the actual 3.5-inch Home background.
    chassis = reference.crop((183, 295, 297, 403))
    bg.paste(chassis.resize((180, 170), Image.Resampling.LANCZOS), (310, 154))
    # Pool thermometer icon from the approved 3.5-inch Home, not a reconstruction.
    pool_icon = reference.crop((215, 234, 264, 263))
    bg.paste(pool_icon.resize((79, 47), Image.Resampling.LANCZOS), (334, 67))
    # Permanent resting pump artwork is important on P-series displays:
    # dynamic xpic frames alone can disappear after native redraw / wake.
    for srcx, x, y in ((0, 90, 305), (300, 632, 305)):
        tile = reference.crop((srcx, 618, srcx + 60, 676))
        bg.paste(tile.resize(DOSER_SIZE, Image.Resampling.LANCZOS), (x, y))
    d = ImageDraw.Draw(bg)
    put_center(d, "Filtration", 400, 323, 19)
    put_center(d, "Mode", 400, 357, 16, (138, 202, 235))
    put_center(d, "Regulation", 213, 389, 15)
    put_center(d, "Traitement", 576, 389, 15)
    for label, x, variant in FOOTER:
        y0, y1 = 412, 472
        c0 = (5, 65, 123) if variant == "blue" else (5, 103, 55)
        c1 = (17, 167, 229) if variant == "blue" else (40, 209, 94)
        # 3.5-inch style: glossy blue/green, highlighted rounded bevel.
        d.rounded_rectangle((x + 2, y0 + 4, x + 142, y1 + 4),
                            radius=10, fill=(0, 7, 19))
        for yy in range(y0 + 1, y1 - 1):
            t = (yy - y0) / (y1 - y0)
            rgb = tuple(round(c1[i] * (1 - t) + c0[i] * t) for i in range(3))
            d.line((x + 8, yy, x + 136, yy), fill=rgb, width=1)
        d.rounded_rectangle((x, y0, x + 140, y1), radius=9,
                            outline=(57, 214, 249), width=3)
        d.line((x + 13, y0 + 5, x + 127, y0 + 5),
               fill=(193, 244, 250), width=2)
        put_center(d, label, x + 70, 444, 16)
    return bg


def make_atlas(reference: Image.Image) -> Image.Image:
    """RGB565-friendly, opaque, independent 60px motor / 78px doser frames."""
    atlas = Image.new("RGB", (800, 200), NAVY)
    # Native 3.5-inch xpic atlas: frame 0=OFF, 1..10=ON.
    for i in range(11):
        tile = reference.crop((350 + i * 42, 510, 392 + i * 42, 552))
        atlas.paste(tile.resize((60, 60), Image.Resampling.LANCZOS), (60 * i, 0))
    # Dosing frames: each pump has 0=OFF, 1..4=injecting.
    for family, src in ((0, 0), (1, 300)):
        for phase in range(5):
            tile = reference.crop((src + phase * 60, 618,
                                   src + phase * 60 + 60, 676))
            atlas.paste(tile.resize(DOSER_SIZE, Image.Resampling.LANCZOS),
                        (family * 390 + phase * 78, 80))
    return atlas


def split_components(path: Path) -> tuple[str, list[str]]:
    src = path.read_text(encoding="utf-8")
    chunks = src.split("\n[[component]]")
    return chunks[0], ["[[component]]" + c for c in chunks[1:]]


def set_props(chunk: str, props: dict[str, object]) -> str:
    for key, value in props.items():
        literal = ('"' + value + '"') if isinstance(value, str) else str(value)
        line = f"{key} = {literal}"
        if re.search(rf"(?m)^{re.escape(key)}\s*=", chunk):
            chunk = re.sub(rf"(?m)^{re.escape(key)}\s*=[^\n]*", lambda _: line, chunk, count=1)
        else:
            chunk = re.sub(r'(?m)^name = "[^"]+"\n', lambda m: m.group(0) + line + "\n",
                           chunk, count=1)
    return chunk


def replace_geometry(path: Path, picture: str) -> None:
    header, chunks = split_components(path)
    header = re.sub(r'(?m)^pic = "picture-\d+"$', f'pic = "{picture}"',
                    header, count=1)
    boxes = {
        "tTime": (226, 9, 94, 37), "tDate": (324, 10, 142, 35),
        "tWifiState": (573, 5, 40, 40), "tAirTemp": (690, 7, 100, 40),
        "tWaterTemp": (419, 81, 146, 40), "t1": (642, 6, 40, 40),
        "tpH": (92, 250, 96, 37), "tORP": (611, 250, 104, 37),
        "tMode": (327, 367, 146, 35),
        "tRegulation": (175, 332, 110, 31),
        "tTraitement": (515, 332, 110, 31),
        "tErrorMessage": (237, 56, 326, 28),
    }
    by_name = {}
    for chunk in chunks:
        match = re.search(r'(?m)^name = "([^"]+)"$', chunk)
        if not match:
            raise RuntimeError("unrecognized Nextion component")
        name = match.group(1)
        if name in by_name:
            raise RuntimeError(f"duplicate native component: {name}")
        by_name[name] = chunk
    if not set(boxes) <= set(by_name):
        raise RuntimeError(f"Origin Home missing native components {set(boxes)-set(by_name)}")
    modified = []
    for name, chunk in by_name.items():
        if name in boxes:
            x, y, w, h = boxes[name]
            chunk = set_props(chunk, dict(x=x, y=y, w=w, h=h))
        # Make the existing native input widgets non-rendering; retain their IDs,
        # state variables and handlers, and add independent transparent hotspots.
        modified.append(chunk)
    touch = [
        ("animFiltration", (341, 167, 118, 130)),
        ("animPH", (90, 305, 78, 75)),
        ("animTraitement", (632, 305, 78, 75)),
        ("animMode", (327, 352, 146, 50)),
        ("animEclairage", (30, 412, 140, 60)),
        ("animAlertes", (330, 412, 140, 60)),
        ("animRobot", (480, 412, 140, 60)),
        ("animReglages", (630, 412, 140, 60)),
    ]
    for name, (x, y, w, h) in touch:
        if name in by_name:
            raise RuntimeError(f"Anim hotspot name already exists: {name}")
        modified.append(f'[[component]]\nname = "{name}"\ntype = "hotspot"\n'
                        f'x = {x}\ny = {y}\nw = {w}\nh = {h}\n')
    # These are real Nextion text objects, not digits embedded in a PNG.
    # Their position corresponds to the approved right-side water meter.
    # Only the Anim candidate receives these two display fields.
    modified.extend([
        '[[component]]\nname = "tAnIdx"\ntype = "text"\nx = 674\ny = 238\nw = 110\nh = 22\nsta = 3\nfont = "Montserrat_20"\npco = "#ffffff"\nxcen = 1\ntxt = "--"\ntxt_maxl = 24\n',
        '[[component]]\nname = "tAnM3"\ntype = "text"\nx = 674\ny = 265\nw = 110\nh = 22\nsta = 3\nfont = "Montserrat_20"\npco = "#ffffff"\nxcen = 1\ntxt = "--"\ntxt_maxl = 24\n',
        '[[component]]\nname = "tmAnimDose"\ntype = "timer"\ntim = 300\n',
        '[[component]]\nname = "vaDoseFrmAn"\ntype = "variable"\n',
        '[[component]]\nname = "vaAnimPHPrev"\ntype = "variable"\nval = -1\n',
        '[[component]]\nname = "vaAnimORPPrev"\ntype = "variable"\nval = -1\n',
    ])
    path.write_text(header + "\n" + "\n".join(modified), encoding="utf-8")


def gauge_code(field: str, prev: str, name: str, x: int, y: int,
               bg: str) -> str:
    cx, cy = x + 108, y + 110
    lines = [
        f"  if({field}.val!={prev}.val)",
        "  {",
        f"    {prev}.val={field}.val",
        f"    xpic {x},{y},{GAUGE_W},{GAUGE_W},{x},{y},@pic({bg})",
        f"    sys2={field}.val",
        "    if(sys2>280)",
        "    {",
        "      sys2=280",
        "    }",
        "    if(sys2<0)",
        "    {",
        "      sys2=0",
        "    }",
        "    sys2+=7",
        "    sys2=sys2/14",
    ]
    for i in range(21):
        theta = math.pi + i * math.pi / 20
        px = round(cx + 70 * math.cos(theta))
        py = round(cy + 70 * math.sin(theta))
        lines += [f"    if(sys2=={i})", "    {",
                  f"      line {cx},{cy},{px},{py},63488",
                  f"      line {cx+1},{cy-1},{px+1},{py-1},65535",
                  "    }"]
    lines += [f"    cirs {cx},{cy},5,65535", f"    ref {name}", "  }"]
    return "\n".join(lines) + "\n"


def adapt_events(path: Path, background: str, animation: str) -> None:
    s = path.read_text(encoding="utf-8")
    # PAGE=Home first, then capability opt-in, then normal full refresh.
    # This never goes into Origin's HMI.
    page_hello = "  printh 23 02 50 00\n"
    if page_hello not in s:
        raise RuntimeError("Origin PAGE Home announcement missing")
    s = s.replace(page_hello, page_hello + "  printh 23 03 60 12 01\n", 1)
    mandatory = (
        "on pageHome.load:", "on pageHome.loadend:", "on bUpdateGauge.down:",
        "on bUpdateBt.down:", "on tmPropeller.timer:",
    )
    if any(k not in s for k in mandatory):
        raise RuntimeError("Origin Home event layout differs; must reconcile HMI first")
    hide = (
        "t13", "p1", "p2", "p0", "p3", "p4", "p5",
        "vapHPercent", "vaOrpPercent", "btPump", "btPHPump", "btCHLPump",
        "btRobot", "btLight", "btFill", "btAlarms", "bMenu", "btWaterTemp",
        "btFiltAuto", "btElectro", "t11", "t12", "t14", "t15", "t16",
        "t0", "t3", "t4", "t6", "t7", "t8", "t9", "t10", "t17", "t18", "tAlerts",
    )
    # We keep all Original native IDs, event handlers, state and page variables.
    pre = "".join(f"  vis {name},0\n" for name in hide)
    pre += "  vaAnimPHPrev.val=-1\n  vaAnimORPPrev.val=-1\n"
    s = s.replace("\non pageHome.loadend:", pre + "\non pageHome.loadend:", 1)
    # The *actual* HMI picture is permanent page backing. Live sprite frames
    # are painted above it at page entry and on the two native tick pathways.
    intro = (
        f"  xpic {PUMP_CORE_X},{PUMP_CORE_Y},60,60,0,0,@pic({animation})\n"
        f"  xpic 90,305,78,75,0,80,@pic({animation})\n"
        f"  xpic 632,305,78,75,390,80,@pic({animation})\n"
    )
    s = s.replace("on pageHome.loadend:\n",
                  "on pageHome.loadend:\n" + intro, 1)
    # Existing motor timer changes phase only when Flow.io says filtration ON.
    motor = (
        "  sys0=varPROP00\n"
        "  sys0*=60\n"
        "  sys0+=60\n"
        f"  xpic {PUMP_CORE_X},{PUMP_CORE_Y},60,60,sys0,0,@pic({animation})\n"
    )
    s = s.replace("  varPROP00%=10\n", "  varPROP00%=10\n" + motor, 1)
    # Filtration STOP is rendered from real state, not from an optimistic toggle.
    needle_off = (
        "    if(sys1==0)\n"
        "    {\n"
        f"      xpic {PUMP_CORE_X},{PUMP_CORE_Y},60,60,0,0,@pic({animation})\n"
        "    }\n"
    )
    marker = "    tmPropeller.en=sys1\n"
    if marker not in s:
        raise RuntimeError("filtration state marker missing in Origin HMI")
    s = s.replace(marker, marker + needle_off, 1)
    # The Origin RSSI xpic slot (x430) overwrites the new date on Anim.
    # Redirect both the restore and live RSSI sprite to the new header slot.
    original_rssi = (
        "    xpic 430,6,40,40,430,6,@pic(picture-0000)\n"
        "    xpic 430,6,40,40,sys1,0,@pic(picture-0014)"
    )
    anim_rssi = (
        f"    xpic 573,6,40,40,573,6,@pic({background})\n"
        "    xpic 573,6,40,40,sys1,0,@pic(picture-0014)"
    )
    if original_rssi not in s:
        raise RuntimeError("Origin Wi-Fi refresh commands differ; reconcile HMI")
    s = s.replace(original_rssi, anim_rssi, 1)
    gauges = (
        gauge_code("vapHPercent", "vaAnimPHPrev", "tpH", *GAUGES[0][1:], background)
        + gauge_code("vaOrpPercent", "vaAnimORPPrev", "tORP", *GAUGES[1][1:], background)
    )
    # Append to the original real-value event; no independent fake values.
    pattern = r"(?ms)^(on bUpdateGauge\.down:\n)(.*?)(?=^on |\Z)"
    if len(re.findall(pattern, s)) != 1:
        raise RuntimeError("cannot find uniquely matched gauge event")
    # Refresh the water-meter's index and total independently; neither value
    # is painted into the background or guessed locally by the Nextion.
    water_meter = (
        "  tAnIdx.txt=globals.vaAnIdx.txt\n"
        "  tAnM3.txt=globals.vaAnM3.txt\n"
    )
    s = re.sub(pattern, lambda m: m.group(1) + m.group(2).rstrip("\n") +
               "\n" + water_meter + gauges + "\n", s, count=1)
    # Keep events in nxwright's native COMPONENT order for byte-exact roundtrip.
    dose = (
        "on animFiltration.down:\n"
        "  printh 23 03 60 09 01\n\n"
        "on animPH.down:\n"
        "  printh 23 03 60 07 01\n\n"
        "on animTraitement.down:\n"
        "  printh 23 03 60 08 01\n\n"
        "on animMode.down:\n"
        "  printh 23 03 60 0A 01\n\n"
        "on animEclairage.down:\n"
        "  printh 23 03 60 0E 01\n\n"
        "on animAlertes.up:\n"
        "  page pageAlarms\n\n"
        "on animRobot.down:\n"
        "  printh 23 03 60 0F 01\n\n"
        "on animReglages.up:\n"
        "  page pageCfgMenu\n"
        "\n"
        "on tmAnimDose.timer:\n"
        "  vaDoseFrmAn.val+=1\n"
        "  vaDoseFrmAn.val%=4\n"
        "  sys1=globals.vaStates.val/2\n"
        "  sys1%=2\n"
        "  sys0=0\n"
        "  if(sys1==1)\n"
        "  {\n"
        "    sys0=vaDoseFrmAn.val\n"
        "    sys0+=1\n"
        "  }\n"
        "  sys0*=78\n"
        f"  xpic 90,305,78,75,sys0,80,@pic({animation})\n"
        "  sys1=globals.vaStates.val/4\n"
        "  sys1%=2\n"
        "  sys0=0\n"
        "  if(sys1==1)\n"
        "  {\n"
        "    sys0=vaDoseFrmAn.val\n"
        "    sys0+=1\n"
        "  }\n"
        "  sys0*=78\n"
        "  sys0+=390\n"
        f"  xpic 632,305,78,75,sys0,80,@pic({animation})\n"
    )
    # Heating is a visible *status* placeholder: Origin's btFill.down does
    # not implement heating, so do not invent a serial action.
    s = s.rstrip() + "\n\n" + dose
    path.write_text(s, encoding="utf-8")


def append_anim_globals(globals_path: Path) -> None:
    """Append optional Anim-only text variables; Origin globals stay unchanged."""
    globals_text = globals_path.read_text(encoding="utf-8")
    fields = (
        "vaAnPrBar", "vaAnM3", "vaAnPHpc", "vaAnORpc",
        "vaAnWX", "vaAnFlow", "vaAnRPM", "vaAnPACsp",
        "vaAnIdx",
    )
    for name in fields:
        if len(name) > 14 or f'name = "{name}"' in globals_text:
            raise RuntimeError(f"Anim global name invalid or already used: {name}")
        globals_text += (
            f'\n[[component]]\nname = "{name}"\ntype = "variable"\n'
            'vscope = 1\nsta = 1\ntxt = "--"\ntxt_maxl = 24\n'
        )
    globals_path.write_text(globals_text, encoding="utf-8")


def append_picture(app_path: Path) -> tuple[str, str]:
    text = app_path.read_text(encoding="utf-8")
    manifest = tomllib.loads(text)
    pictures = manifest["pictures"]
    indices = [int(p.split("-")[-1]) for p in pictures]
    number = max(indices) + 1
    # Protect against leftover files not registered in app.toml.
    picdir = app_path.parent / "pictures"
    while (picdir / f"picture-{number:04}.png").exists():
        number += 1
    names = (f"picture-{number:04}", f"picture-{number+1:04}")
    pattern = r"(?ms)^pictures = \[(.*?)^\]"
    match = re.search(pattern, text)
    if not match:
        raise RuntimeError("nxwright app pictures list missing")
    current = match.group(1).rstrip()
    newlist = current + "\n" + "".join(f'    "{name}",\n' for name in names)
    updated = text[:match.start()] + "pictures = [" + newlist + "]" + text[match.end():]
    app_path.write_text(updated, encoding="utf-8")
    return names


def stage(origin_source: Path, dest: Path) -> None:
    if dest.exists():
        raise FileExistsError(f"candidate already exists (never overwrite): {dest}")
    if not origin_source.is_dir() or not (origin_source / "app.toml").is_file():
        raise FileNotFoundError("Pass a freshly extracted Origin .HMI nxwright source")
    app = tomllib.loads((origin_source / "app.toml").read_text(encoding="utf-8"))
    if app.get("screen") != "NX8048P050" or "pageHome" not in app.get("pages", []):
        raise RuntimeError("This Anim candidate requires the actual Origin 5/7-inch HMI")
    atlas = Image.open(ATLAS_35).convert("RGB")
    if atlas.size != (812, 676):
        raise RuntimeError(f"approved 3.5-inch native atlas changed: {atlas.size}")
    # No tracked release file is written; this folder is disposable.
    shutil.copytree(origin_source, dest)
    bg_id, anim_id = append_picture(dest / "app.toml")
    make_background(atlas).save(dest / "pictures" / (bg_id + ".png"))
    make_atlas(atlas).save(dest / "pictures" / (anim_id + ".png"))
    append_anim_globals(dest / "pages/globals.page.toml")
    replace_geometry(dest / "pages/pageHome.page.toml", bg_id)
    adapt_events(dest / "pages/pageHome.nx", bg_id, anim_id)
    # Backstop: original HMI & artist-approved 3.5 sprites never mutated.
    print(f"[NEXTION ANIM] Candidate ONLY: {dest}")
    print(f"[NEXTION ANIM] Origin remains master: {MASTER}")
    print(f"[NEXTION ANIM] new picture ids: {bg_id}, {anim_id}")
    print("[NEXTION ANIM] Not yet compiled or approved; never put in OTA manifest.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin-extracted", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    digest_before = hashlib.sha256(MASTER.read_bytes()).hexdigest()
    stage(args.origin_extracted.resolve(), args.out.resolve())
    if hashlib.sha256(MASTER.read_bytes()).hexdigest() != digest_before:
        raise AssertionError("BUG: Origin HMI was modified")
    print("[NEXTION ANIM] PASS: master HMI SHA256 unchanged")


if __name__ == "__main__":
    main()
