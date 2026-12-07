"""Owner-approved 3-D curved mini-doser vanes, with FIXED metal hubs.

The sprite PNG is a 76x38 (2 x 38x38) extract from the exact rotor artwork
the user chose. The HMI builder does NOT redraw the original 800x480 pool
artwork. It modifies only the circular moving part of each 46x62 mini-doser
tile; the original steel casing, pipes, label and buttons stay pixel-exact.
Only Pillow is required (Windows/Linux/macOS; no NumPy at build time).
"""
from __future__ import annotations

import hashlib
import math
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SPRITE_SIZE = (38, 38)
DOSER_FRAME_SIZE = (46, 62)
PIVOTS = ((24, 24), (22, 24))
# Pixel-measured chamber centres in immutable approved 800x480 artwork.
# The selected 3-D sprites have off-centre metal spindles (+0.6 px pH,
# +1.7 px ORP relative to the nominal 19px atlas centre).
# Registration corrects the actual spindle, never the casing or pipes.
HOUSING_CENTERS = ((23.5, 24.0), (21.5, 24.0))
HUB_REGISTRATION_OFFSETS = ((-1, 0), (-2, 0))
PHASES = 8
DEGREES_PER_FRAME = 15  # 3 vanes: 120 degrees = seamless cycle
CHAMBER_RADIUS = 16.0
APPROVED_SPRITE_SHA256 = "363d7b1f6387e74e29957ceb99297bc873ea22652475fe1ebf32a8fcc0217678"


def load_realistic_rotors(path: Path) -> tuple[Image.Image, Image.Image]:
    raw = Path(path).read_bytes()
    actual = hashlib.sha256(raw).hexdigest()
    if actual != APPROVED_SPRITE_SHA256:
        raise AssertionError(f"3-D mini-doser artwork is not the selected version: {actual}")
    with Image.open(path) as image:
        if image.size != (76, 38):
            raise ValueError(f"Expected approved 76x38 transparent vane atlas: {image.size}")
        rgba = image.convert("RGBA")
    source_rotors = (rgba.crop((0, 0, 38, 38)),
                     rgba.crop((38, 0, 76, 38)))
    centered_rotors = []
    for rotor, (shift_x, shift_y) in zip(source_rotors, HUB_REGISTRATION_OFFSETS):
        # Transparent translation (not wraparound): no displaced yellow
        # pixels may reappear on the other side of a 38px sprite tile.
        centered = Image.new("RGBA", SPRITE_SIZE, (0, 0, 0, 0))
        centered.paste(rotor, (shift_x, shift_y))
        centered_rotors.append(centered)
    return tuple(centered_rotors)


def clean_chamber(reference: Image.Image, cx: int, cy: int) -> Image.Image:
    """Replace OLD flat yellow sample blades ONLY inside moving disc."""
    source = reference.convert("RGB")
    if source.size != DOSER_FRAME_SIZE:
        raise ValueError(f"Expected exact 46x62 Nextion mini-doser: {source.size}")
    out = source.copy()
    pixels = out.load()
    for y in range(source.height):
        for x in range(source.width):
            radius = math.hypot(x - cx, y - cy)
            if radius > CHAMBER_RADIUS:
                continue
            navy = (4, 27 + int(4 * radius / CHAMBER_RADIUS),
                    49 + int(8 * radius / CHAMBER_RADIUS))
            alpha = max(0.0, min(1.0, (CHAMBER_RADIUS - radius) / 2))
            old = pixels[x, y]
            pixels[x, y] = tuple(round(old[k] * (1 - alpha) + navy[k] * alpha)
                                  for k in range(3))
    return out


def draw_rotor_phase(reference: Image.Image, realistic: Image.Image,
                     cx: int, cy: int, phase: int) -> Image.Image:
    """Animate sculpted yellow blades, but NOT central bearing or casing."""
    if not 0 <= phase < PHASES or realistic.size != SPRITE_SIZE:
        raise ValueError("Invalid 3-D mini-doser sprite/frame")
    base = clean_chamber(reference, cx, cy).convert("RGBA")
    rotor = realistic.convert("RGBA")
    if phase:
        rotor = rotor.rotate(phase * DEGREES_PER_FRAME,
                             resample=Image.Resampling.BICUBIC,
                             center=(19, 19), expand=False)

    # Nextion xpic tiles are opaque: never let any translucent rotor pixel
    # smear beyond the exact circular chamber and into its blue steel trim.
    circular = Image.new("L", SPRITE_SIZE, 0)
    cp = circular.load()
    for y in range(38):
        for x in range(38):
            distance = math.hypot(x - 19, y - 19)
            cp[x, y] = round(255 * max(0.0, min(1.0, 17.1 - distance)))
    rotor.putalpha(ImageChops.multiply(rotor.getchannel("A"), circular))
    base.alpha_composite(rotor, (cx - 19, cy - 19))

    # Permanent nickel bearing overlay: no rotating spiral or hub wobble.
    bearing = realistic.convert("RGBA")
    stationary_mask = Image.new("L", SPRITE_SIZE, 0)
    ImageDraw.Draw(stationary_mask).ellipse((13, 13, 25, 25), fill=255)
    stationary_mask = stationary_mask.filter(ImageFilter.GaussianBlur(radius=.35))
    bearing_alpha = ImageChops.multiply(bearing.getchannel("A"), stationary_mask)
    # Force fully opaque centre pixels, otherwise source antialias alpha
    # (247..254) blends in a changing rotated blade beneath the metal hub.
    # This caused 1px hub jitter which the real native 8-frame gate caught.
    alpha_pixels = bearing_alpha.load()
    for y in range(16, 23):
        for x in range(16, 23):
            if math.hypot(x - 19, y - 19) <= 3.2:
                alpha_pixels[x, y] = 255
    bearing.putalpha(bearing_alpha)
    base.alpha_composite(bearing, (cx - 19, cy - 19))
    return base.convert("RGB")
