#!/usr/bin/env python3
"""Deterministic full-color Home icons + native 800x480 browse-row continuations.

Both 5-inch/7-inch TFTs consume the SAME editable HMI and these RGB assets.
No transparent PNG layers: Nextion xpic displays a precomposed source image.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import math
import sys

from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "nextion/tests/NX8048P050_011/7.0.0/source"
BG = "picture-0000.png"
S = 4
ICON_SIZE = 40
BLUE = (10, 201, 255)
TEAL = (38, 243, 230)
GOLD = (255, 201, 39)
TEXT_BORDER = (198, 195, 198)
ROW_COLOR = (49, 52, 49)


def blended(background: Image.Image, shade: tuple[int, int, int],
            opacity: float) -> Image.Image:
    return Image.blend(background, Image.new("RGB", background.size, shade),
                       opacity)


def icon_bg(wallpaper: Image.Image, x: int, y: int) -> Image.Image:
    # Home sidebar t13: black, aph=70; blur gives a soft transition that
    # closely follows the real backdrop without a hard square border.
    base = wallpaper.crop((x, y, x + ICON_SIZE, y + ICON_SIZE))
    return blended(base, (0, 0, 0), 0.55).resize(
        (ICON_SIZE*S, ICON_SIZE*S), Image.Resampling.BICUBIC)


def water_icon(bg: Image.Image) -> Image.Image:
    out = bg.copy()
    d = ImageDraw.Draw(out, "RGBA")
    q = lambda vals: [(round(x*S), round(y*S)) for x, y in vals]
    # Subtle diffuse turquoise halo around the drop.
    halo = Image.new("RGBA", out.size, (0,0,0,0))
    h = ImageDraw.Draw(halo, "RGBA")
    h.ellipse((6*S,6*S,35*S,37*S), fill=(7,173,255,90))
    halo = halo.filter(ImageFilter.GaussianBlur(4*S))
    out = Image.alpha_composite(out.convert("RGBA"), halo)
    d = ImageDraw.Draw(out, "RGBA")
    # Graduated droplet with controlled facets and a crisp white outline.
    outer = q([(20,3),(10,15),(8,23),(9,29),(13,34),(20,37),(27,34),
               (31,29),(32,23),(29,15)])
    d.polygon(outer, fill=(0,119,201,245))
    d.polygon(q([(20,6),(15,14),(12,22),(14,30),(19,34),(23,34),(27,29),
                 (29,23),(25,13)]), fill=(4,192,244,238))
    d.polygon(q([(19,8),(13,21),(15,31),(20,34),(22,32),(20,26)]),
              fill=(90,253,255,155))
    d.line(outer+[outer[0]], fill=(208,255,255,245), width=round(1.7*S),
           joint="curve")
    d.arc((12*S,15*S,27*S,30*S), 120, 236, fill=(255,255,255,215),
          width=round(2*S))
    d.ellipse((14*S,17*S,17*S,20*S),fill=(255,255,255,220))
    return out.convert("RGB").resize((40,40), Image.Resampling.LANCZOS)


def air_icon(bg: Image.Image) -> Image.Image:
    out=bg.copy()
    halo=Image.new("RGBA",out.size,(0,0,0,0))
    dh=ImageDraw.Draw(halo,"RGBA")
    dh.ellipse((10*S,1*S,36*S,27*S),fill=(255,178,15,90))
    out=Image.alpha_composite(out.convert("RGBA"),
                              halo.filter(ImageFilter.GaussianBlur(4*S)))
    d=ImageDraw.Draw(out,"RGBA")
    # Gold sun and short polished rays, aligned away from the cloud.
    cx,cy,r=26,14,7
    for deg in range(0,360,45):
        theta=math.radians(deg)
        x0,y0=cx+10*math.cos(theta),cy+10*math.sin(theta)
        x1,y1=cx+13*math.cos(theta),cy+13*math.sin(theta)
        d.line((round(x0*S),round(y0*S),round(x1*S),round(y1*S)),
               fill=(255,210,61,243),width=round(1.6*S))
    d.ellipse(((cx-r)*S,(cy-r)*S,(cx+r)*S,(cy+r)*S),
              fill=(255,194,41,255),outline=(255,242,158,255),width=round(1.5*S))
    d.ellipse((22*S,10*S,27*S,15*S),fill=(255,255,220,150))
    # Pale-blue cloud shadow and white upper highlight.
    d.ellipse((3*S,22*S,23*S,35*S),fill=(10,104,181,180))
    d.ellipse((14*S,16*S,35*S,35*S),fill=(17,111,181,205))
    d.rounded_rectangle((5*S,25*S,36*S,35*S),radius=5*S,
                        fill=(53,184,227,235))
    d.ellipse((7*S,18*S,24*S,32*S),fill=(206,244,255,255))
    d.ellipse((16*S,21*S,34*S,33*S),fill=(231,249,255,255))
    d.rounded_rectangle((8*S,25*S,34*S,34*S),radius=4*S,
                        fill=(208,245,255,255))
    d.arc((7*S,16*S,26*S,31*S),200,319,fill=(255,255,255,255),
          width=round(2*S))
    return out.convert("RGB").resize((40,40),Image.Resampling.LANCZOS)


def browse_atlas(wallpaper: Image.Image, x: int, w: int) -> Image.Image:
    # Complement the text component's own 80%-opacity, #313431 fill.
    # Picture 0000 is the native 799x480 image, cropped (not stretched).
    result=Image.new("RGB",(w,54*6))
    for i in range(6):
        y=50+56*i
        original=wallpaper.crop((x,y,x+w,y+54))
        # Page's tBckGround black, then row shade. Match left-cell tint.
        original=blended(original,(0,0,0),0.55)
        original=blended(original,ROW_COLOR,0.45)
        draw=ImageDraw.Draw(original)
        draw.line((0,0,w-1,0),fill=TEXT_BORDER,width=1)
        draw.line((0,53,w-1,53),fill=TEXT_BORDER,width=1)
        draw.line((w-1,0,w-1,53),fill=TEXT_BORDER,width=1)
        result.paste(original,(0,i*54))
    return result


def native_table_background(wallpaper: Image.Image, left_edge: int,
                            x: int = 18, y: int = 47,
                            w: int = 764, h: int = 337) -> Image.Image:
    """Pre-render six entire full-width rows into an actual HMI picture.

    Unlike runtime xpic, a native picture component redraws automatically when
    the page loads or wakes, independently of ESP32/UDP HMI identity detection.
    It has the same bounds/component name as the former tBckGround object:
    no new touch component or editor overlap is introduced.
    """
    base = wallpaper.crop((x, y, x + w, y + h)).convert("RGB")
    # Approximate the original 70%-black translucent tBckGround text.
    base = blended(base, (0, 0, 0), 0.70)
    for i in range(6):
        row_y = 50 + 56 * i - y
        # Always draw the ENTIRE 6-row line on the native backing. The
        # labels and value/button widgets will paint above it on runtime data.
        start = 20 - x
        right = 780 - x
        rect = (start, row_y, right, row_y + 54)
        under = base.crop(rect)
        fill = blended(under, ROW_COLOR, 0.80)
        base.paste(fill, (start, row_y))
        draw = ImageDraw.Draw(base)
        # Native labels draw their own borders on the left. Continue top and
        # bottom horizontal rules through the entire unused right-hand area.
        draw.line((start, row_y, right - 1, row_y),
                  fill=TEXT_BORDER, width=1)
        draw.line((start, row_y + 53, right - 1, row_y + 53),
                  fill=TEXT_BORDER, width=1)
        draw.line((right - 1, row_y, right - 1, row_y + 53),
                  fill=TEXT_BORDER, width=1)
    return base


def footer_skin(wallpaper: Image.Image, x: int,
                pressed: bool = False) -> Image.Image:
    """One precisely 70x54 native button picture, with a complete border.

    The Nextion image-button (sta=2) draws the source bitmap from its own
    (0,0), NOT from the full-screen coordinate of the component. A full-screen
    button picture therefore showed only a black square on the real device.
    Each button gets its own normal/pressed picture, cropped from the ACTUAL
    pool wallpaper at the exact component coordinate, then decorated with a
    full anti-aliased rounded border. No U-shaped clipped historical border.
    """
    base = wallpaper.crop((x, 393, x + 70, 447)).convert("RGB")
    scale = 4
    image = base.resize((70 * scale, 54 * scale), Image.Resampling.BICUBIC)
    overlay = Image.new("RGBA", image.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay, "RGBA")
    frame = (3*scale,2*scale, (70-4)*scale,(54-3)*scale)
    fill = (14, 111, 178, 225) if pressed else (5, 48, 101, 225)
    border = (184, 255, 255, 255) if pressed else (221, 246, 255, 255)
    draw.rounded_rectangle(frame, radius=12*scale, fill=fill,
                           outline=border, width=2*scale)
    draw.arc((8*scale,6*scale,62*scale,47*scale), 198, 332,
             fill=(237,255,255,80), width=scale)
    return Image.alpha_composite(image.convert("RGBA"), overlay).convert(
        "RGB").resize((70,54), Image.Resampling.LANCZOS)


FOOTER_BUTTON_X = {
    "bHome":18, "bBack":102, "bPrev":266, "bNext":464,
    "bHelp":626, "bValid":712,
}
FOOTER_PICTURE_IDS = {
    "bHome":(22,23), "bBack":(24,25), "bPrev":(26,27),
    "bNext":(28,29), "bHelp":(30,31), "bValid":(32,33),
}


def build(source: Path, preview: Path | None) -> None:
    pictures=source/"pictures"
    wallpaper=Image.open(pictures/BG).convert("RGB")
    if wallpaper.size not in {(799,480),(800,480)}:
        raise ValueError(f"Native wallpaper size changed: {wallpaper.size}")
    icons=Image.new("RGB",(80,40))
    icons.paste(water_icon(icon_bg(wallpaper,506,6)),(0,0))
    icons.paste(air_icon(icon_bg(wallpaper,647,7)),(40,0))
    files={
        # Historical runtime assets remain ID-stable; the next four resources
        # are permanent native Nextion components, not runtime xpic calls.
        "picture-0015.png":icons,
        "picture-0016.png":browse_atlas(wallpaper,444,336),
        "picture-0017.png":browse_atlas(wallpaper,584,196),
        "picture-0018.png":icons.crop((0,0,40,40)),
        "picture-0019.png":icons.crop((40,0,80,40)),
        "picture-0020.png":native_table_background(wallpaper,444),
        "picture-0021.png":native_table_background(wallpaper,584),

    }
    for name, x in FOOTER_BUTTON_X.items():
        normal, pressed = FOOTER_PICTURE_IDS[name]
        files[f"picture-{normal:04}.png"] = footer_skin(wallpaper, x, False)
        files[f"picture-{pressed:04}.png"] = footer_skin(wallpaper, x, True)
    for name,picture in files.items():
        path=pictures/name
        picture.save(path,format="PNG",optimize=True)
        print(f"[NEXTION-800-ART] {path.name} {picture.size}",flush=True)
    if preview:
        preview.mkdir(parents=True,exist_ok=True)
        # Composites are expressly visual references, not a simulator photo.
        home=wallpaper.copy()
        home.paste(icons.crop((0,0,40,40)),(506,6))
        home.paste(icons.crop((40,0,80,40)),(647,7))
        home.save(preview/"colored-temperature-icons-source-composite.png")
        for model,x in (("config",444),("alarms",584)):
            full=wallpaper.copy()
            background=files["picture-0020.png" if model=="config" else "picture-0021.png"]
            full.paste(background,(18,47))
            full.save(preview/f"{model}-full-width-browse-rows-source-composite.png")
        footer_preview = wallpaper.copy()
        for name, x in FOOTER_BUTTON_X.items():
            first = FOOTER_PICTURE_IDS[name][0]
            footer_preview.paste(files[f"picture-{first:04}.png"],(x,393))
        footer_preview.save(preview/"footer-native-all-borders-complete.png")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source",type=Path,default=SOURCE)
    parser.add_argument("--preview",type=Path)
    args=parser.parse_args()
    build(args.source,args.preview)


if __name__=="__main__":
    try:
        main()
    except (OSError,ValueError) as err:
        sys.exit(f"ERROR: {err}")
