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
    "approved_real_wave_logo": (20, 6, 79, 32),
    "live_time": (248, 5, 341, 31),
    "live_date": (371, 5, 550, 31),
    "live_outside_temperature": (705, 5, 792, 31),
    "wifi_sample_cleanup": (589, 5, 630, 33),
    "live_water_temperature": (347, 113, 502, 169),
    "water_thermometer_shift": (309, 94, 353, 171),
    "water_wave_removal": (362, 163, 463, 189),
    "ph_needle": (185, 76, 196, 122),
    "ph_pigment_6_9_to_7_0": (120, 58, 168, 117),
    "orp_needle": (598, 76, 639, 126),  # full old shaft/hub halo; no dial title or ticks
    "pressure_needle": (76, 216, 85, 252),
    "ph_value": (154, 154, 228, 177),  # includes the approved 49x7 pH dash cleanup
    "orp_value": (584, 153, 632, 175),
    "pressure_value": (44, 283, 92, 303),
    "water_meter_litres": (673, 244, 760, 261),
    "ph_bottle_percentage": (139, 340, 182, 364),
    "orp_bottle_percentage": (221, 340, 265, 364),
    # Authorized owner correction: make yellow ORP body/shoulders exactly
    # the same geometry as the blue pH body, preserving pipe and filling.
    "matched_doser_bottle": (210, 307, 276, 369),
    "spot_off_frame": (30, 388, 94, 442),
    "approved_filling_elbow": (690, 314, 800, 375),  # owner's approved small patch
    "pac_setpoint_digits": (589, 238, 615, 269),
    # Only the four 40px controls authorized by the owner; never make
    # the entire PAC, pump or doseuse housing mutable.
    "filtration_power_switch": (385, 216, 425, 256),
    "ph_power_switch": (170, 266, 210, 306),
    "orp_power_switch": (250, 266, 290, 306),
    "pac_power_switch": (585, 268, 625, 308),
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
    # A previous patch cleared the duck while erasing the nearby example
    # temperature. Its bright yellow/orange body is INVIOLABLE, even though
    # part of it intersects the temperature rectangle authorized above.
    a=approved.convert("RGB").load()
    c=candidate.convert("RGB").load()
    for y in range(73,139):
        for x in range(439,521):
            r,g,b=a[x,y]
            if r>135 and g>75 and r-b>80 and g-b>35 and c[x,y]!=(r,g,b):
                raise AssertionError(
                    "APPROVED DUCK CHANGED while cleaning pool temperature"
                    f" at {(x,y)}; no sprite repaint is authorized")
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
