#!/usr/bin/env python3
"""Build the transparent monochrome Wi-Fi atlas shared by BOTH 5/7-inch TFTs.

The existing RSSI encoding is preserved: 0 = disconnected, 1 = dot only,
2..4 = dot plus one, two or three active arcs. Active segments are white;
inactive segments are translucent grey. P-series pictures preserve PNG alpha.
The Home event restores the wallpaper before drawing each transparent tile.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source"
BG_NAME = "picture-0000.png"
ASSET_NAME = "picture-0014.png"
X, Y, W, H = 430, 6, 38, 40
S = 4
ACTIVE = (255, 255, 255, 255)
INACTIVE = (160, 160, 160, 112)


def frame(level: int) -> Image.Image:
    if level not in range(5):
        raise ValueError(f"RSSI level must be 0..4, got {level}")
    image = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    cx, cy = 19.0, 29.0
    # Preserve the existing geometry and the number of active arcs per tier.
    for ring in range(1, 4):
        radius = 6.0 + ring * 5.5
        rect = tuple(round(v * S) for v in
                     (cx-radius, cy-radius, cx+radius, cy+radius))
        color = ACTIVE if level >= ring+1 else INACTIVE
        draw.arc(rect, 205, 335, fill=color, width=3*S)
    dot = ACTIVE if level else INACTIVE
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
    atlas = Image.new("RGBA", (W*5, H), (0, 0, 0, 0))
    for level in range(5):
        atlas.paste(frame(level), (level*W, 0))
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
            page = base.convert("RGBA")
            page.alpha_composite(atlas.crop((level*W,0,(level+1)*W,H)), (X,Y))
            montage.paste(page.convert("RGB"), (800*level,0))
        montage.save(preview, format="PNG", optimize=True)
    print(f"[WIFI-800] 5 transparent monochrome frames, 38x40, {path}")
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
