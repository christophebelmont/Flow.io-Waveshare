"""Tiny, deterministic pH pigment correction on the *existing* 800x480 art.

The approved PNG is NEVER modified or rescaled. Only the original colored
pigment in the left pH arc is recolored. All digits, white graduation marks,
needle, chrome bezel, surrounding pool and independent ORP gauge stay intact.

The tick marked '7.0' is located at 39 degrees above the horizontal on this
approved artwork, not at a hypothetical 45-degree mathematical division.
That measured tick is the exact orange/green border.
"""
from __future__ import annotations

import colorsys
import math
from PIL import Image, ImageChops

PH_CX, PH_CY = 189.0, 116.0
PH_RED_ORANGE_ANGLE = 29.0  # pH 6.9 in this ARTWORK
PH_ORANGE_GREEN_ANGLE = 39.0  # pH 7.0, aligned with the real white tick
PH_CHANGED_BOUNDS = (120, 58, 168, 117)


def correct_ph_arc(approved: Image.Image, candidate: Image.Image) -> int:
    """Recolor only existing pigment, sampling existing approved paint.

    Returns the count of modified pixels. No solid shape or replacement dial
    is drawn and no new graphic is invented. Called on a COPY of the original
    only; source artifact and its pinned SHA-256 remain byte-identical.
    """
    if approved.size != (800, 480) or candidate.size != approved.size:
        raise ValueError("A pH correction requires the approved 800x480 wallpaper")
    source = approved.convert("RGB")
    pixels = source.load()
    dest = candidate.load()
    count = 0

    # Pixel centres avoid an off-by-one wedge crossing the original 7.0 tick.
    for y in range(58, 117):
        for x in range(120, 168):
            dx = PH_CX - (x + .5)
            dy = PH_CY - (y + .5)
            radius = math.hypot(dx, dy)
            if not (48.0 <= radius <= 65.8):
                continue
            angle = math.degrees(math.atan2(dy, dx))
            if not (0 <= angle <= 61):
                continue
            original = pixels[x, y]
            red, green, blue = original
            hue, saturation, brightness = colorsys.rgb_to_hsv(
                red / 255, green / 255, blue / 255)
            source_hue = hue * 360
            # The face is navy/black, tick marks are white, ring is cyan.
            # None belongs to this colored pigment; leave every pixel intact.
            if (saturation < .12 or brightness < .09
                    or not (source_hue < 160 or source_hue >= 345)
                    or red + green < blue * 1.10):
                continue
            if angle < PH_RED_ORANGE_ANGLE:
                reference_angle = 8      # the ORIGINAL red paint
            elif angle < PH_ORANGE_GREEN_ANGLE:
                reference_angle = 32     # the ORIGINAL orange paint
            else:
                reference_angle = 74     # the ORIGINAL green paint
            sample_radians = math.radians(reference_angle)
            px = round(PH_CX - radius * math.cos(sample_radians))
            py = round(PH_CY - radius * math.sin(sample_radians))
            sampled = pixels[px, py]
            sample_hue, sample_sat, sample_brightness = colorsys.rgb_to_hsv(
                *(component / 255 for component in sampled))
            if (sample_sat <= .12 or sample_brightness <= .07 or
                    not (sample_hue * 360 < 160 or sample_hue * 360 > 345)):
                sample_hue = (0 if reference_angle == 8 else (
                    25 if reference_angle == 32 else 115)) / 360
                sample_sat = max(saturation, .66)
                sample_brightness = brightness
            if reference_angle == 74 and sample_sat > .12:
                # The existing green arc has a dark outer rim and a satin
                # inner face. Reuse those tones instead of a fluorescent
                # flat green patch, which caused the earlier visual glitches.
                saturation = sample_sat
                if radius > 59:
                    brightness = min(brightness, sample_brightness)
            else:
                saturation = max(.65, min(saturation, sample_sat))
            recolored = colorsys.hsv_to_rgb(
                sample_hue, saturation, brightness)
            new = tuple(round(v * 255) for v in recolored)
            if new != original:
                dest[x, y] = new
                count += 1
    if not (400 <= count <= 1000):
        raise AssertionError(f"Unbounded/incomplete pH correction: {count} pixels")
    return count


def check_ph_only(approved: Image.Image, candidate: Image.Image) -> None:
    """Specific fail-closed regression: never modify outside the pH arc box."""
    diff = ImageChops.difference(
        approved.convert("RGB"), candidate.convert("RGB"))
    region = diff.getbbox()
    if region is None:
        raise AssertionError("The pH thresholds were not corrected")
    x0, y0, x1, y1 = region
    l, t, r, b = PH_CHANGED_BOUNDS
    if not (l <= x0 < x1 <= r and t <= y0 < y1 <= b):
        raise AssertionError(f"Other wallpaper elements were modified: {region}")
    p = candidate.convert("RGB")
    white_tick = (144, 79)
    if p.getpixel(white_tick) != approved.convert("RGB").getpixel(white_tick):
        raise AssertionError("The 7.0 white tick was redrawn")
    # Color sample points outside tick antialiasing and bezel.
    import colorsys as cs
    for degree, lower, upper in ((20, -1, 15), (34, 15, 55), (47, 85, 145)):
        rad = math.radians(degree)
        x = round(PH_CX - 58 * math.cos(rad))
        y = round(PH_CY - 58 * math.sin(rad))
        rgb = p.getpixel((x, y))
        hh, ss, _ = cs.rgb_to_hsv(*(v / 255 for v in rgb))
        hh = hh * 360
        if degree == 20:
            hh = min(hh, 360 - hh)
        if not (lower <= hh <= upper and ss > .25):
            raise AssertionError(f"Wrong pH color at {degree}°: {rgb}")
