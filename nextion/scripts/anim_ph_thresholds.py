"""Approved-left pH arc correction, limited to EXISTING pigment only.

No artist background is regenerated. Keep the 7.0 white tick, font, chrome,
needle and other pixels byte-for-byte identical to the approved lossless PNG.
"""
from __future__ import annotations

import colorsys
import math
from PIL import Image, ImageChops

PH_CENTER = (189.0, 116.0)
PH_RED_ORANGE_ANGLE = 30.0
PH_ORANGE_GREEN_ANGLE = 40.0
PH_CHANGED_BOUNDS = (120, 58, 168, 117)


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3 - 2 * t)


def correct_ph_arc(approved: Image.Image, candidate: Image.Image) -> int:
    """Adjust the original pigment with antialiased hue transitions.

    This does NOT draw a replacement arc, reconstruct any bezel, or change
    any part of the 800x480 approved source image. Both the steel trim and
    original white pH graduation ticks remain unmodified.
    """
    if approved.size != (800, 480) or candidate.size != approved.size:
        raise ValueError("Need exact owner-approved 800x480 artwork")
    reference = approved.convert("RGB")
    original, dest = reference.load(), candidate.load()
    changed = 0

    for y in range(58, 117):
        for x in range(120, 168):
            dx = PH_CENTER[0] - (x + .5)
            dy = PH_CENTER[1] - (y + .5)
            radius = math.hypot(dx, dy)
            if not (51.0 < radius < 66.7):
                continue
            angle = math.degrees(math.atan2(dy, dx))
            if not (0 <= angle <= 63.0):
                continue

            rgb = original[x, y]
            hue, saturation, brightness = colorsys.rgb_to_hsv(
                *(component / 255.0 for component in rgb))
            source_hue = hue * 360

            # Only actual red/orange/yellow/green dial pigment. Discard
            # white ticks, navy face, cyan outer glow, chrome and dark pixels.
            if (brightness < .075 or saturation < .20 or 163 < source_hue < 343
                    or (rgb[2] > rgb[1] * 1.05 and
                        rgb[2] > rgb[0] * .96)):
                continue

            # Measured against the original white '7.0' tick at 40°:
            # < 6.9 red; 6.9..7.0 orange; 7.0+ green. Use a roughly
            # one-pixel smoothstep rather than a jagged staircase.
            orange = 27 + 4 * min(1.0, max(0.0, (angle - 30.0) / 10.0))
            red_orange = smoothstep(29.0, 31.0, angle)
            orange_green = smoothstep(39.35, 40.65, angle)
            target_hue = ((orange * red_orange) * (1 - orange_green)
                          + 116.0 * orange_green)

            # Existing approved green from 59° onward requires no changes.
            if angle >= 59.0 and 75 <= source_hue <= 154:
                continue

            if angle >= 40.0:
                # Match saturation/brightness against a genuine green
                # pigment pixel at the SAME radius, preserving the original
                # satin face, dark outer edge and antialiasing.
                donor_angle = math.radians(70.0)
                ox = round(PH_CENTER[0] - radius * math.cos(donor_angle))
                oy = round(PH_CENTER[1] - radius * math.sin(donor_angle))
                donor_hue, donor_sat, donor_brightness = colorsys.rgb_to_hsv(
                    *(component / 255.0 for component in original[ox, oy]))
                if 80 < donor_hue * 360 < 145 and donor_brightness > .2:
                    saturation = (saturation + donor_sat) / 2.0
                    brightness = min(
                        brightness, max(donor_brightness, brightness * .76))
            elif 22 < angle < 30:
                saturation = min(1.0, saturation * 1.04)

            updated = tuple(
                round(component * 255) for component in colorsys.hsv_to_rgb(
                    target_hue / 360.0, saturation, brightness))
            if updated != rgb:
                dest[x, y] = updated
                changed += 1

    if not 400 <= changed <= 1000:
        raise AssertionError(f"Unbounded/incomplete pH correction: {changed}")
    return changed


def check_ph_only(approved: Image.Image, candidate: Image.Image) -> None:
    """Fail if ANY pixel outside the minute approved pH-color box changes."""
    original = approved.convert("RGB")
    result = candidate.convert("RGB")
    diff = ImageChops.difference(original, result)
    bbox = diff.getbbox()
    if bbox is None:
        raise AssertionError("The pH thresholds were not corrected")
    left, top, right, bottom = PH_CHANGED_BOUNDS
    if not (left <= bbox[0] < bbox[2] <= right
            and top <= bbox[1] < bbox[3] <= bottom):
        raise AssertionError(f"Other wallpaper elements were modified: {bbox}")

    # The 7.0 tick, pH center, needle, plants, duck, ORP, PAC and all other
    # wallpaper pixels must remain verbatim from the approved original.
    for pixel in ((144, 79), (189, 116), (151, 96),
                  (320, 122), (535, 247), (566, 88)):
        if original.getpixel(pixel) != result.getpixel(pixel):
            raise AssertionError(f"Approved static/tick pixel changed: {pixel}")

    # Assert REAL hue, not merely a plausible count of changed pixels.
    for angle, lower, upper in ((20, -8, 15), (35, 15, 62),
                                (47, 85, 145)):
        radians = math.radians(angle)
        point = (round(PH_CENTER[0] - 58 * math.cos(radians)),
                 round(PH_CENTER[1] - 58 * math.sin(radians)))
        rgb = result.getpixel(point)
        hue, saturation, _ = colorsys.rgb_to_hsv(
            *(channel / 255 for channel in rgb))
        hue *= 360
        if angle == 20:
            hue = min(hue, 360 - hue)
        if not (lower <= hue <= upper and saturation > .25):
            raise AssertionError(
                f"Wrong pH pigment at {angle} degrees: {point}={rgb}")
