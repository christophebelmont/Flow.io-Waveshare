#!/usr/bin/env python3
"""Losslessly repack the NX4832 3.5-inch Home atlas, test candidate ONLY.

The original HMI is authoritative. Extract it with pinned nxwright first.
No graphic detail, rendered pixel, timer cadence, OTA file or original
release is changed by this script. Only atlas source coordinates in Home
are adapted. Every static/dynamic tile is checked for bit-exact equality.
"""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import shutil

from PIL import Image, ImageChops

ATLAS = "pictures/picture-0003.png"
PROGRAM = "pages/pageHome.nx"
ORIGINAL_SIZE = (812, 676)
COMPACT_SIZE = (606, 580)
NAVY = (4, 18, 37)


def patch_once(data: str, old: str, new: str) -> str:
    count = data.count(old)
    if count != 1:
        raise ValueError(f"Expected one exact Nextion expression, found {count}: {old!r}")
    return data.replace(old, new)


def expected_patches() -> tuple[tuple[str, str], ...]:
    return (
        ("xpic 219,136,42,42,350,510,HomeGaugepic",
         "xpic 219,136,42,42,380,0,HomeGaugepic"),
        ("sys0=temp*42\n  sys0+=350\n  xpic 219,136,42,42,sys0,510,HomeGaugepic",
         "sys0=temp%3\n  sys0*=42\n  sys0+=380\n"
         "  sys1=temp/3\n  sys1*=42\n  xpic 219,136,42,42,sys0,sys1,HomeGaugepic"),
        ("xpic 192,249,96,53,390,0,HomeGaugepic",
         "xpic 192,249,96,53,510,0,HomeGaugepic"),
        ("xpic 192,249,96,53,510,0,HomeGaugepic",
         "xpic 192,249,96,53,510,53,HomeGaugepic"),
        ("sys1=sys0*43\n    xpic 425,1,43,38,sys1,580,HomeGaugepic",
         "sys1=sys0*43\n    sys1+=350\n    xpic 425,1,43,38,sys1,510,HomeGaugepic"),
        ("sys0*=60\n  xpic 0,238,60,58,sys0,618,HomeGaugepic",
         "sys0*=58\n  sys0+=190\n  xpic 0,238,60,58,480,sys0,HomeGaugepic"),
        ("sys0*=60\n  sys0+=300\n  xpic 420,238,60,58,sys0,618,HomeGaugepic",
         "sys0*=58\n  sys0+=190\n  xpic 420,238,60,58,540,sys0,HomeGaugepic"),
    )


def tiles() -> list[tuple[str, tuple[int, int, int, int], tuple[int, int]]]:
    t: list[tuple[str, tuple[int, int, int, int], tuple[int, int]]] = []
    # Keep gauge/case artwork and the entire 480x320 background byte-identical.
    t.extend((
        ("gauge_ph", (0, 0, 190, 190), (0, 0)),
        ("gauge_orp", (190, 0, 380, 190), (190, 0)),
        ("alarm_ok", (390, 0, 486, 53), (510, 0)),
        ("alarm_active", (510, 0, 606, 53), (510, 53)),
        ("full_home_background", (0, 190, 480, 510), (0, 190)),
    ))
    for severity in range(5):
        x = severity * 70
        t.append((f"pressure_{severity}", (x, 510, x + 70, 580), (x, 510)))
    for phase in range(11):
        x = 350 + phase * 42
        t.append((f"motor_{phase}", (x, 510, x + 42, 552),
                  (380 + phase % 3 * 42, phase // 3 * 42)))
    for level in range(5):
        x = level * 43
        t.append((f"wifi_{level}", (x, 580, x + 43, 618), (350 + x, 510)))
    for phase in range(5):
        x = phase * 60
        y = 190 + phase * 58
        t.extend((
            (f"ph_inject_{phase}", (x, 618, x + 60, 676), (480, y)),
            (f"orp_inject_{phase}", (300 + x, 618, 360 + x, 676), (540, y)),
        ))
    return t


def repack(original: Image.Image) -> Image.Image:
    original = original.convert("RGB")
    if original.size != ORIGINAL_SIZE:
        raise ValueError(f"Original RGB atlas is {original.size}, not {ORIGINAL_SIZE}")
    output = Image.new("RGB", COMPACT_SIZE, NAVY)
    occupied = Image.new("1", COMPACT_SIZE, 0)
    for name, rect, dest in tiles():
        width, height = rect[2] - rect[0], rect[3] - rect[1]
        new_box = (dest[0], dest[1], dest[0] + width, dest[1] + height)
        if not (0 <= new_box[0] < new_box[2] <= COMPACT_SIZE[0]
                and 0 <= new_box[1] < new_box[3] <= COMPACT_SIZE[1]):
            raise AssertionError(f"Tile outside compact atlas: {name} {new_box}")
        if occupied.crop(new_box).getbbox() is not None:
            raise AssertionError(f"Overlapping source tiles: {name} {new_box}")
        output.paste(original.crop(rect), dest)
        occupied.paste(1, new_box)
    for name, rect, dest in tiles():
        w, h = rect[2] - rect[0], rect[3] - rect[1]
        expected = original.crop(rect)
        actual = output.crop((dest[0], dest[1], dest[0] + w, dest[1] + h))
        if ImageChops.difference(expected, actual).getbbox() is not None:
            raise AssertionError(f"Non-identical RGB pixels in {name}")
    return output


def compare_other_files(origin: Path, optimized: Path) -> None:
    for source in sorted(origin.rglob("*")):
        if not source.is_file():
            continue
        rel = source.relative_to(origin).as_posix()
        if rel in (ATLAS, PROGRAM):
            continue
        target = optimized / rel
        if not target.is_file() or source.read_bytes() != target.read_bytes():
            raise AssertionError(f"Non-home Nextion resource was modified: {rel}")


def prepare(origin: Path, optimized: Path) -> None:
    if optimized.exists():
        raise FileExistsError(f"Refusing to overwrite candidate: {optimized}")
    if not (origin / PROGRAM).is_file() or not (origin / ATLAS).is_file():
        raise FileNotFoundError("Origin must be a complete nxwright extraction of the official HMI")
    optimized.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(origin, optimized)
    source = (origin / PROGRAM).read_text(encoding="utf-8")
    rewritten = source
    # The alarm success constant would collide with the active expression
    # if replaced in the wrong order. Replace active first, then normal.
    patches = list(expected_patches())
    patches[2], patches[3] = patches[3], patches[2]
    # Replace the active expression only where its original conditional occurs.
    # Otherwise the newly written normal expression would be picked up.
    for index, (old, new) in enumerate(patches):
        rewritten = patch_once(rewritten, old, new)
    (optimized / PROGRAM).write_text(rewritten, encoding="utf-8")
    with Image.open(origin / ATLAS) as image:
        compact = repack(image)
    compact.save(optimized / ATLAS, optimize=True)
    compare_other_files(origin, optimized)
    with Image.open(optimized / ATLAS) as image:
        if image.size != COMPACT_SIZE:
            raise AssertionError("Compact atlas dimensions changed")
    print("PASS: all source pages (except Home xpic coordinates), all other pictures and fonts byte-identical")
    print(f"PASS: {len(tiles())} sprite/atlas regions visually pixel-identical")
    print(f"ATLAS {ORIGINAL_SIZE[0]}x{ORIGINAL_SIZE[1]} -> {COMPACT_SIZE[0]}x{COMPACT_SIZE[1]}")
    old = ORIGINAL_SIZE[0] * ORIGINAL_SIZE[1] * 2
    new = COMPACT_SIZE[0] * COMPACT_SIZE[1] * 2
    print(f"RGB565 theoretical delta = {old-new:,} bytes ({100*(old-new)/old:.1f}%)")


def verify(origin: Path, optimized: Path) -> None:
    compare_other_files(origin, optimized)
    with Image.open(origin / ATLAS) as before, Image.open(optimized / ATLAS) as after:
        expected = repack(before)
        if ImageChops.difference(expected, after.convert("RGB")).getbbox() is not None:
            raise AssertionError("Actual compact picture pixels do not match source tiles")
    source = (origin / PROGRAM).read_text(encoding="utf-8")
    actual = (optimized / PROGRAM).read_text(encoding="utf-8")
    patches = list(expected_patches())
    patches[2], patches[3] = patches[3], patches[2]
    for old, new in patches:
        source = patch_once(source, old, new)
    if source != actual:
        raise AssertionError("Unexpected native Nextion Home script changes")
    print("PASS: lossless compact 3.5-inch candidate verified against authoritative HMI")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if args.verify:
        verify(args.origin, args.out)
    else:
        prepare(args.origin, args.out)


if __name__ == "__main__":
    main()
