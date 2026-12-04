"""Immutable owner-approved Anime wallpaper: only live-data regions may change.

This is the single source of truth for intentional, SMALL background changes.
Everything outside these rectangles MUST remain pixel-identical to the actual
800x480 artwork loaded by build_anim_candidate.py. Animation atlas tiles live
in a separate picture and must not alter the static background elsewhere.
"""
from __future__ import annotations

from PIL import Image, ImageChops, ImageDraw

SIZE = (800, 480)

# x0,y0,x1,y1 (end-exclusive), in approved-left 800x480 coordinates.
# Do NOT include entire instruments, PAC, motor, bottles or footer buttons:
# their stationary geometry is protected by the pixel comparison.
DYNAMIC_WALLPAPER_REGIONS = {
    "live_time": (248, 7, 341, 29),
    "live_date": (371, 7, 550, 30),
    "live_outside_temperature": (706, 8, 792, 31),
    "live_water_temperature": (348, 113, 502, 169),
    "ph_needle": (185, 76, 195, 116),
    "orp_needle": (598, 76, 633, 116),
    "pressure_needle": (77, 216, 83, 248),
    "ph_value": (154, 155, 228, 175),
    "orp_value": (575, 155, 628, 175),
    "pressure_value": (44, 283, 92, 303),
    "water_meter_litres": (673, 244, 760, 261),
    "ph_bottle_percentage": (139, 340, 182, 364),
    "orp_bottle_percentage": (221, 340, 265, 364),
    "spot_off_frame": (30, 388, 94, 442),
}


def assert_stationary_artwork_preserved(approved: Image.Image,
                                       candidate: Image.Image) -> None:
    """Fail the build, not just CI, on ANY accidental static-pixel repaint."""
    if approved.size != SIZE or candidate.size != SIZE:
        raise ValueError(f"Expected approved 800x480 image, got "
                         f"{approved.size} / {candidate.size}")
    mask = Image.new("L", SIZE, 0)
    painter = ImageDraw.Draw(mask)
    for name, rect in DYNAMIC_WALLPAPER_REGIONS.items():
        l, t, r, b = rect
        if not (0 <= l < r <= SIZE[0] and 0 <= t < b <= SIZE[1]):
            raise ValueError(f"Dynamic region out of bounds: {name}={rect}")
        painter.rectangle((l, t, r-1, b-1), fill=255)
    differences = ImageChops.difference(approved.convert("RGB"),
                                        candidate.convert("RGB"))
    # Disable comparison only inside EXPLICIT mutable regions.
    differences.paste((0, 0, 0), (0, 0, *SIZE), mask)
    changed = differences.getbbox()
    if changed:
        x0,y0,x1,y1 = changed
        raise AssertionError(
            "APPROVED STATIC ARTWORK MODIFIED outside the authorized dynamic "
            f"regions at bbox={(x0,y0,x1,y1)}; refuse rendering/commit")


def verify_static_pixels_with_error_injection(approved: Image.Image,
                                              candidate: Image.Image) -> None:
    """Regression: a change in the PAC bezel MUST be refused."""
    assert_stationary_artwork_preserved(approved, candidate)
    injected = candidate.convert("RGB").copy()
    original = injected.getpixel((498, 227))
    injected.putpixel((498, 227), tuple(255-v for v in original))
    try:
        assert_stationary_artwork_preserved(approved, injected)
    except AssertionError:
        pass
    else:
        raise AssertionError("Regression: protected PAC bezel was silently repainted")
