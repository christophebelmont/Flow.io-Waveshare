"""Shared owner-approved ON/OFF bezel for all four Anime equipment switches.

Two graphic states (80x40 RGBA source) render native 40x40 RGB xpic tiles.
The Nextion chooses a state only after Flow.io confirms the equipment bit.
All local backgrounds are preserved outside each authorized 40x40 region.
"""
from __future__ import annotations

import hashlib
from pathlib import Path
from PIL import Image

SIZE = 40
SWITCHES = (
    ("filtration", 334, 316, 1),
    ("ph", 170, 266, 2),
    ("orp", 250, 266, 4),
    ("pac", 585, 268, 2048),
)
ICON_SHA256 = "fd6838b7f15d0a52b14f4d727d843d295da47a3fee0c4a3ed07d21aa30bf10de"


def load_icons(path: Path) -> Image.Image:
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    if digest != ICON_SHA256:
        raise AssertionError(f"Approved 40px ON/OFF art changed: {digest}")
    with Image.open(path) as source:
        if source.size != (SIZE*2, SIZE) or source.mode != "RGBA":
            raise AssertionError(
                f"Shared ON/OFF resource must be 80x40 RGBA: {source.size} / {source.mode}")
        return source.copy()


def switch_tile(reference: Image.Image, name: str, x: int, y: int,
                enabled: bool, icons: Image.Image) -> Image.Image:
    if name not in {item[0] for item in SWITCHES}:
        raise ValueError(f"Unknown power switch: {name}")
    if not (0 <= x < x+SIZE <= 800 and 0 <= y < y+SIZE <= 480):
        raise AssertionError("Switch outside approved 800x480 screen")
    tile = reference.crop((x,y,x+SIZE,y+SIZE)).convert("RGB")
    pixels = tile.load()
    if name == "filtration":
        # Erase only the old square control from the navy wallpaper.
        for yy in range(318,350):
            left=reference.getpixel((330,yy))
            right=reference.getpixel((376,yy))
            for xx in range(338,370):
                t=(xx-338)/31
                pixels[xx-x,yy-y]=tuple(round((1-t)*left[k]+t*right[k])
                                         for k in range(3))
    elif name == "pac":
        # Remove the old square but preserve the 3-D white PAC cabinet.
        for yy in range(272,304):
            left=reference.getpixel((586,yy))
            right=reference.getpixel((623,yy))
            for xx in range(589,621):
                t=(xx-589)/31
                pixels[xx-x,yy-y]=tuple(round((1-t)*left[k]+t*right[k])
                                         for k in range(3))
    # Original small doseuse rings fit under the 40px opaque round controls.
    source_x = SIZE if enabled else 0
    icon = icons.crop((source_x,0,source_x+SIZE,SIZE)).convert("RGBA")
    return Image.alpha_composite(tile.convert("RGBA"),icon).convert("RGB")
