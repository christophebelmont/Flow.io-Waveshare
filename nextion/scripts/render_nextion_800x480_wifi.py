#!/usr/bin/env python3
"""Build original-theme 800x480 Home Wi-Fi RSSI atlas for BOTH 5/7-inch TFTs.

Matches the hardware RSSI encoding already used by the approved 3.5-inch HMI:
  level 0 = disconnected (muted)
  level 1 = weak (red)
  level 2 = moderate (red + amber)
  level 3 = good (red + amber + cyan)
  level 4 = strong (red + amber + cyan + green)
This single RGB atlas is used by a native Nextion xpic command at 430,6.
The tile background is cropped from the existing 800x480 Home picture,
so the original background remains unaltered and there is no black rectangle.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "nextion/tests/NX8048P050_011/7.0.0/source"
BG_NAME = "picture-0000.png"
ASSET_NAME = "picture-0014.png"
X, Y, W, H = 430, 6, 38, 40
S = 4
# Exactly the same four colors and muted hue as the 3.5-inch approved design.
COLORS = ((255, 80, 88), (255, 197, 38), (9, 218, 250), (111, 243, 40))
INACTIVE = (64, 93, 119)


def frame(background: Image.Image, level: int) -> Image.Image:
    if level not in range(5):
        raise ValueError(f"RSSI level must be 0..4, got {level}")
    region = background.crop((X, Y, X + W, Y + H))
    image = region.resize((W * S, H * S), Image.Resampling.BICUBIC).convert("RGB")
    draw = ImageDraw.Draw(image)
    cx, cy = 19.0, 29.0
    # Three ascending arcs: each tier adds a colored arc.
    for ring in range(1, 4):
        radius = 6.0 + ring * 5.5
        rect = tuple(round(v * S) for v in
                     (cx-radius, cy-radius, cx+radius, cy+radius))
        color = COLORS[ring] if level >= ring+1 else INACTIVE
        draw.arc(rect, 205, 335, fill=color, width=3*S)
    dot = COLORS[level-1] if level else INACTIVE
    draw.ellipse(tuple(round(v*S) for v in
                      (cx-3, cy-3, cx+3, cy+3)), fill=dot)
    return image.resize((W, H), Image.Resampling.LANCZOS)


def build(source: Path, preview: Path | None = None) -> Path:
    picture_dir = source / "pictures"
    bg = Image.open(picture_dir / BG_NAME).convert("RGB")
    # The archived native Home wallpaper is deliberately 799x480 even
    # though its page is 800x480; do not resize it or touch its pixels.
    if bg.size not in ((799, 480), (800, 480)):
        raise ValueError(f"expected original 799/800x480 Home wallpaper; got {bg.size}")
    atlas = Image.new("RGB", (W*5, H))
    for level in range(5):
        atlas.paste(frame(bg, level), (level*W, 0))
    path = picture_dir / ASSET_NAME
    path.parent.mkdir(parents=True, exist_ok=True)
    atlas.save(path, format="PNG", optimize=True)
    if preview is not None:
        preview.parent.mkdir(parents=True, exist_ok=True)
        # 800x480 Home screenshot-level preview: show all five levels side by side.
        base = Image.new("RGB", (800, 480), (0, 0, 0))
        base.paste(bg, (0, 0))
        montage = Image.new("RGB", (800*5, 480))
        for level in range(5):
            page = base.copy()
            page.paste(atlas.crop((level*W,0,(level+1)*W,H)), (X,Y))
            montage.paste(page, (800*level,0))
        montage.save(preview, format="PNG", optimize=True)
    print(f"[WIFI-800] 5 frames, 38x40, actual 800x480 Home background, {path}")
    return path


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--preview", type=Path, default=None)
    args = parser.parse_args()
    build(args.source, args.preview)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as err:
        sys.exit(f"ERROR: {err}")
