"""Localized owner-approved Anime header corrections, not a wallpaper redraw.

Only the original wave glyph is replaced with the exact cropped user image.
Old example time/date/air/Wi-Fi pixels are cleared from four live areas.
All the native decorative neon borders, wordmark and pool art remain intact.
"""
from pathlib import Path
from PIL import Image, ImageChops

LOGO_LOCATION=(20,7)
LOGO_SIZE=(55,24)
HEADER_HOLES=(
    ("time",(248,5,341,31),235),
    ("date",(371,5,550,31),366),
    ("outside",(706,5,792,31),700),
    ("wifi",(589,5,629,33),578),
)


def prepare_live_header(background: Image.Image, approved: Image.Image,
                        real_wave_path: Path) -> None:
    if approved.size!=(800,480) or background.size!=approved.size:
        raise ValueError("Expected the owner-approved 800x480 artwork")
    if not real_wave_path.is_file():
        raise FileNotFoundError(f"Owner-supplied wave logo missing: {real_wave_path}")
    with Image.open(real_wave_path) as f:
        wave=f.convert("RGBA")
    if wave.size!=LOGO_SIZE:
        raise ValueError("The user's cropped 55x24 logo has unexpected dimensions")
    for y in range(6,32):
        col=approved.getpixel((17,y))
        for x in range(20,79):
            background.putpixel((x,y),col)
    background.paste(wave,LOGO_LOCATION,wave)
    # Do NOT interpolate horizontally through bright text, borders, or old
    # icons: this caused the grey smears under outdoor text and Wi-Fi.
    # Donors are source-exact dark pixels on the same scanline.
    for _name,(left,top,right,bottom),donor in HEADER_HOLES:
        for y in range(top,bottom):
            col=approved.getpixel((donor,y))
            for x in range(left,right):
                background.putpixel((x,y),col)


def verify_live_header_only(approved: Image.Image, candidate: Image.Image,
                            wave_path: Path) -> None:
    scratch=approved.convert("RGB").copy()
    prepare_live_header(scratch,approved.convert("RGB"),wave_path)
    for box in ((20,6,79,32),)+tuple(r for _,r,_ in HEADER_HOLES):
        if ImageChops.difference(scratch.crop(box),candidate.crop(box)).getbbox():
            raise AssertionError(f"Header correction wrong in bounded region {box}")
    for box in ((80,3,210,35),(210,0,218,37),(344,0,355,37),
                (559,0,569,37),(631,0,642,37),(694,0,705,37)):
        if ImageChops.difference(approved.crop(box),candidate.crop(box)).getbbox():
            raise AssertionError(f"Approved wordmark or neon separator changed: {box}")
