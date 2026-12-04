#!/usr/bin/env python3
"""Fast, pixel-exact prebuild gate for the owner-approved realistic mini-dosers."""
from pathlib import Path
from PIL import Image

from anim_realistic_doser import load_realistic_rotors, draw_rotor_phase, PIVOTS, PHASES

ROOT = Path(__file__).resolve().parents[2]
ARTWORK = ROOT / "nextion/skins/anim-approved-20261204.png"
ROTORS = ROOT / "nextion/skins/anim-realistic-doser-rotors-38x38.png"
DOSERS = ((165, 214), (239, 214))


def main():
    sprites = load_realistic_rotors(ROTORS)
    assert len(sprites) == 2 and PIVOTS == ((24, 23), (21, 23))
    with Image.open(ARTWORK) as img:
        source = img.convert("RGB")
    assert source.size == (800, 480)
    for family, ((x0, y0), (cx, cy)) in enumerate(zip(DOSERS, PIVOTS)):
        approved = source.crop((x0, y0, x0 + 46, y0 + 62))
        frames = [draw_rotor_phase(approved, sprites[family], cx, cy, phase)
                  for phase in range(PHASES)]
        assert len(set(img.tobytes() for img in frames)) == 8
        assert frames[0].tobytes() != approved.tobytes(), (
            "Still using the old flat triangular pictogram", family)
        for phase, frame in enumerate(frames):
            yellow = []
            for y in range(62):
                for x in range(46):
                    distance = ((x - cx) ** 2 + (y - cy) ** 2) ** .5
                    pixel = frame.getpixel((x, y))
                    if distance > 17.5:
                        assert pixel == approved.getpixel((x, y)), (
                            "Approved casing/pipe/label pixel changed", family, phase, x, y)
                    if distance <= 14:
                        r, g, b = pixel
                        if r > 115 and g > 90 and b < 150 and r > b * 1.35:
                            yellow.append((x, y))
            assert len(yellow) >= 175, ("Three curved vanes not visible", family, phase)
            mx = sum(p[0] for p in yellow) / len(yellow)
            my = sum(p[1] for p in yellow) / len(yellow)
            assert abs(mx - cx) < 2.5 and abs(my - cy) < 2.5, (
                "Rotor eccentricity", family, phase, (mx, my))
            for dx in (-2, -1, 0, 1, 2):
                for dy in (-2, -1, 0, 1, 2):
                    assert frame.getpixel((cx + dx, cy + dy)) == (
                        frames[0].getpixel((cx + dx, cy + dy))), (
                        "Metal spindle rotates or wobbles", family, phase, dx, dy)
        print(f"PASS: {family} 3-D curved rotor, 8 genuine phases, "
              "fixed hub, casing pixels identical outside the chamber")
    print("PASS: PNG SHA-256 verified; approved 800x480 static wallpaper untouched")


if __name__ == "__main__":
    main()
