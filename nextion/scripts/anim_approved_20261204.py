"""Visual components of the owner-approved Anime Home — 2026-12-04.

All pictures are derived only for pageHomeAnim. Do not copy native digits, device
states or example telemetry into the wallpaper. Preserve on-device coordinates,
shared UART/UDP state ownership, Origin picture IDs and 5/7-inch model pairing.
"""
from __future__ import annotations

import colorsys
import math
from PIL import Image, ImageDraw, ImageFilter

NAVY = (2, 20, 45)


def _blend(a: tuple[int, int, int], b: tuple[int, int, int], t: float):
    return tuple(round(a[i]*(1-t)+b[i]*t) for i in range(3))


def spotlight(reference: Image.Image, phase: int, box: tuple[int, int, int, int]) -> Image.Image:
    """64x54 brushed-aluminium recessed pool spot. OFF has NO emitted light.

    The light itself changes but the enclosing bottom button always keeps the
    original blue rim. Five tiles = OFF and four subtle ON pulses.
    """
    if phase not in range(5):
        raise ValueError(f"Unknown spot phase {phase}")
    x0,y0,w,h=box
    source=reference.convert("RGB")
    tile=source.crop((x0,y0,x0+w,y0+h))
    tp=tile.load()
    # Remove the obsolete icon using actual pixels of the same footer.
    # Do not touch the text region or the blue outer button border.
    for y in range(h):
        c0=source.getpixel((x0-3,y0+y))
        c1=source.getpixel((x0+w+3,y0+y))
        for x in range(w):
            tp[x,y]=_blend(c0,c1,min(1,max(0,(x+3)/(w+5))))
    tile=tile.convert("RGBA")
    active=phase!=0
    pulse=(0,0,9,15,7)[phase]
    if active:
        # Soft light spill belongs in the icon's sprite; no green box.
        glow=Image.new("RGBA",(w,h),(0,0,0,0))
        gd=ImageDraw.Draw(glow)
        gd.ellipse((6,12,w-5,h-2),fill=(255,214,105,145+pulse))
        gd.polygon(((22,33),(44,33),(61,53),(5,53)),fill=(255,224,153,100))
        glow=glow.filter(ImageFilter.GaussianBlur(radius=6))
        tile=Image.alpha_composite(tile,glow)
    d=ImageDraw.Draw(tile)
    d.ellipse((4,7,w-4,h-5),fill=(2,10,19,255))
    d.ellipse((3,4,w-5,h-9),fill=(54,69,76,255),outline=(5,12,23,255),width=2)
    d.arc((4,4,w-5,h-9),184,358,fill=(243,251,255,255),width=4)
    d.arc((6,6,w-7,h-11),2,178,fill=(113,126,133,255),width=4)
    d.ellipse((10,10,w-11,h-15),fill=(3,14,25,255),
              outline=(184,198,205,255),width=2)
    if active:
        d.ellipse((13,13,w-14,h-18),fill=(255,242,190,255),
                  outline=(255,255,245,255),width=2)
        d.arc((12,12,w-13,h-17),180,352,fill=(255,255,255,255),width=3)
    else:
        d.ellipse((13,13,w-14,h-18),fill=(27,38,47,255),
                  outline=(89,108,116,255),width=2)
        # Recessed, unlit LED elements, not a dim yellow ON lamp.
        for xx in range(19,47,7):
            for yy in (20,27,34):
                d.ellipse((xx,yy,xx+2,yy+2),fill=(70,78,79,255))
    return tile.convert("RGB")


def alarm_tile(reference: Image.Image, active: bool) -> Image.Image:
    """Same original blue action button. ONLY the warning triangle changes.

    Green no alarms, red alarm. The text, border, surface, spacing and original
    triangle silhouette are stable. Never replace the triangle with a tick.
    """
    box=(220,382,400,448)
    tile=reference.crop(box).convert("RGB")
    if active:
        return tile
    px=tile.load()
    for y in range(8,62):
        for x in range(10,78):
            r,g,b=px[x,y]
            hue,sat,v=colorsys.rgb_to_hsv(r/255,g/255,b/255)
            # Convert the full red icon including soft pink antialiasing
            # and dark red glow. The previous narrow saturation threshold
            # left the rejected RED outline around the GREEN warning shape.
            if (r>27 and sat>.10 and (hue<.12 or hue>.80)
                    and r>g*1.04 and r>b*.92):
                nr,ng,nb=colorsys.hsv_to_rgb(.34,max(.52,sat),v)
                px[x,y]=(round(nr*255),round(ng*255),round(nb*255))
    return tile


def blue_robot_on(reference: Image.Image, icon: Image.Image,
                  icon_box: tuple[int,int,int,int]) -> tuple[Image.Image, Image.Image]:
    """Robot ON uses exactly the blue OFF border, no green frame.

    Return the ON footer tile and the empty icon background for animation
    composition. Do not repaint unrelated lighting or alarm status.
    """
    left,top,right,bottom=(405,382,589,448)
    button=reference.crop((left,top,right,bottom)).convert("RGB")
    # Carefully erase only old robot artwork, not the native blue button trim.
    bx,by,bw,bh=icon_box
    locx,locy=bx-left,by-top
    clean=button.copy()
    p=clean.load()
    src=button.load()
    for y in range(max(6,locy),min(60,locy+bh)):
        leftcolor=src[14,y];rightcolor=src[103,y]
        for x in range(max(18,locx),min(99,locx+bw)):
            p[x,y]=_blend(leftcolor,rightcolor,(x-18)/81)
    icon_ground=clean.crop((locx,locy,locx+bw,locy+bh)).convert("RGBA")
    painted=icon_ground.copy()
    painted.alpha_composite(icon)
    clean.paste(painted.convert("RGB"),(locx,locy))
    # No green outline, green ON text, or green robot background whatsoever.
    return clean,icon_ground



def on_footer_status(tile: Image.Image) -> Image.Image:
    """Replace the baked OFF label only in active light/robot footer tiles.

    Both buttons retain their BLUE border and original title. OFF remains on
    their persistent wallpaper; an ON icon cannot coexist with an OFF caption.
    """
    pic=tile.convert("RGB")
    p=pic.load()
    width,height=pic.size
    # This status occupies the top-right interior. Fade the old glyph into a
    # vertical blend of adjacent clean dark-blue pixels, not a square patch.
    left=width-55
    right=width-7
    source=pic.copy()
    for y in range(7,25):
        a=source.getpixel((left-2,y))
        b=source.getpixel((right+1,y))
        for x in range(left,right):
            t=(x-left)/(right-left)
            p[x,y]=_blend(a,b,t)
    d=ImageDraw.Draw(pic)
    from font_compat import load_font
    d.text((width-35,11),"ON",font=load_font(11,bold=True),
           fill=(63,247,113),anchor="mm")
    return pic


def power_icon(on: bool, side: int = 32) -> Image.Image:
    """Matching four square ON/OFF power tiles; never a round red control."""
    pic=Image.new("RGB",(side,side),NAVY)
    d=ImageDraw.Draw(pic)
    if on:
        d.rounded_rectangle((1,1,side-2,side-2),radius=6,
                            fill=(10,140,21),outline=(139,255,111),width=2)
        d.rounded_rectangle((4,4,side-5,side-6),radius=5,
                            fill=(17,206,35),outline=(48,231,55),width=2)
        d.line((6,5,side-8,5),fill=(197,255,196),width=2)
    else:
        d.rounded_rectangle((1,1,side-2,side-2),radius=6,
                            fill=(16,34,52),outline=(120,156,171),width=2)
        d.rounded_rectangle((4,4,side-5,side-6),radius=5,
                            fill=(30,48,57),outline=(50,80,96),width=1)
    white=(250,255,249) if on else (172,194,203)
    d.arc((9,9,23,24),40,320,fill=white,width=3)
    d.line((16,6,16,17),fill=white,width=3)
    return pic


def hoses(image: Image.Image) -> None:
    """Glossy, curved dosing lines. Physical fittings remain at bottle caps.

    Draw only outside the mini-doser animated sprite rectangles, otherwise a
    timer redraw could cut a tube or make it blink.
    """
    overlay=Image.new("RGBA",image.size,(0,0,0,0))
    dr=ImageDraw.Draw(overlay)
    def tube(points,low,mid,gloss):
        dr.line(points,fill=(*low,255),width=9,joint="curve")
        dr.line(points,fill=(*mid,255),width=6,joint="curve")
        dr.line([(x-1,y-1) for x,y in points],fill=(*gloss,235),width=2,joint="curve")
    blue=[(151,303),(150,298),(150,291),(151,283),(157,278),(162,273),(163,265)]
    orange=[(249,302),(249,298),(251,292),(257,289),(270,287),
            (278,281),(283,274),(284,264)]
    tube(blue,(2,91,178),(0,161,240),(149,233,255))
    tube(orange,(169,65,8),(255,144,14),(255,225,129))
    # Polished threaded couplings on the *actual* bottle tops.
    for cx,cy in ((151,303),(249,302)):
        dr.rounded_rectangle((cx-7,cy-5,cx+7,cy+3),radius=2,
                              fill=(80,131,150),outline=(225,241,247),width=1)
        dr.line((cx-5,cy-3,cx+5,cy-3),fill=(238,251,255),width=1)
    composed=Image.alpha_composite(image.convert("RGBA"),overlay)
    image.paste(composed.convert("RGB"))
