#!/usr/bin/env python3
"""Stage a shared Settings/Alarms background for the 3.5 Nextion, test ONLY.

The actual 480x320 background pictures 0042/0062 have identical RGB pixels
in rows 0..267, and differ only in the footer rows 268..319. Reuse 0042 as
both page backgrounds, turn 0062 into a 480x52 footer picture, and add this
as the first Alarms component (below all touch and text elements).

All native event sources, pages, all other pictures/fonts and non-footer
visual data are kept byte-identical. The 3.5 K series does NOT support
transparent text (sta=3), unlike the 800x480 models. Its footer counters
use the common background crop; native preview compares their repaint.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import shutil

from PIL import Image, ImageChops

CFG = "pictures/picture-0042.png"
ALARMS = "pictures/picture-0062.png"
PAGE = "pages/pageAlarms.page.toml"
Y = 268
SIZE = (480, 320)
FOOTER_SIZE = (480, 52)
FOOTER_TEXT = {"t0", "nPage", "nPages"}


def same_rgb(a: Image.Image, b: Image.Image) -> bool:
    return ImageChops.difference(a.convert("RGB"), b.convert("RGB")).getbbox() is None


def output_component() -> str:
    return """[[component]]
name = "pAlarmFooter"
type = "picture"
x = 0
y = 268
w = 480
h = 52
pic = "picture-0062"

"""


def assemble_text(text: str) -> str:
    page, sep, components = text.partition("[[component]]\n")
    if not sep or page.count('pic = "picture-0062"') != 1:
        raise AssertionError("Original Alarms page must use exactly one background picture")
    page = page.replace('pic = "picture-0062"', 'pic = "picture-0042"')
    rewritten = [page, output_component()]
    for chunk in components.split("[[component]]\n"):
        if not chunk.strip():
            continue
        name_match = re.search(r'^name = "([^"]+)"$', chunk, re.M)
        if name_match is None:
            raise AssertionError("Alarms component without a name")
        name = name_match.group(1)
        if name in FOOTER_TEXT and chunk.count("sta = 0") != 1:
            raise AssertionError(f"Unexpected original footer component {name}")
        # Legacy 3.5 K-series can only crop from a full-screen background.
        # This is a conservative fallback; measure resulting redraw pixels
        # on real simulator previews before considering test publication.
        chunk = chunk.replace('picc = "picture-0062"', 'picc = "picture-0042"')
        rewritten += ["[[component]]\n", chunk]
    result = "".join(rewritten)
    if result.count('pic = "picture-0062"') != 1 or 'picc = "picture-0062"' in result:
        raise AssertionError("Stale Alarms background dependency remained")
    if result.count("pAlarmFooter") != 1:
        raise AssertionError("Expected one footer picture below foreground widgets")
    return result


def compare_unmodified(src: Path, dst: Path) -> None:
    for source in src.rglob("*"):
        if source.is_file():
            rel = source.relative_to(src)
            if rel.as_posix() in (ALARMS, PAGE):
                continue
            target = dst / rel
            if not target.is_file() or source.read_bytes() != target.read_bytes():
                raise AssertionError(f"Unexpected HMI change outside Alarms layout: {rel}")


def build(src: Path, dest: Path) -> None:
    if dest.exists():
        raise FileExistsError(f"Refusing overwrite: {dest}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(src, dest)

    with Image.open(src / CFG) as settings_im, Image.open(src / ALARMS) as alarms_im:
        settings = settings_im.convert("RGB")
        alarms = alarms_im.convert("RGB")
        if settings.size != SIZE or alarms.size != SIZE:
            raise AssertionError("Settings and Alarms background dimensions changed")
        if not same_rgb(settings.crop((0, 0, 480, Y)), alarms.crop((0, 0, 480, Y))):
            raise AssertionError("Settings/Alarms shared upper 268 rows are not pixel-identical")
        footer = alarms.crop((0, Y, 480, 320))
        reconstructed = settings.copy()
        reconstructed.paste(footer, (0, Y))
        if not same_rgb(reconstructed, alarms):
            raise AssertionError("Shared background plus footer differs from original Alarms pixels")
        footer.save(dest / ALARMS, optimize=True)

    old_toml = (src / PAGE).read_text(encoding="utf-8")
    (dest / PAGE).write_text(assemble_text(old_toml), encoding="utf-8")
    compare_unmodified(src, dest)
    with Image.open(dest / ALARMS) as cropped:
        assert cropped.size == FOOTER_SIZE
    print("PASS: Settings/Alarms background pixel-identical over all 153,600 screen pixels")
    print("PASS: all other images, page event scripts and fonts byte-identical")
    print("PASS: cropped Alarms footer + legacy K-series background crop counters")
    print("WARN: 3.5 K has no sta=3 transparency; verify dynamic footer repaints")
    print("SAVING_RGB565_BYTES", 480 * Y * 2)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    build(args.origin, args.out)


if __name__ == "__main__":
    main()
