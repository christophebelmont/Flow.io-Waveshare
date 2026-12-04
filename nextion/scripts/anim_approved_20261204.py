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
    """Preserve the EXACT owner-approved 3D metal spot for ON.

    The reference LEFT wallpaper already contains the approved high-detail
    recessed steel spotlight, its warm gold lens and the light rays. We must
    NEVER redraw it as a different generic ring. The OFF bitmap only darkens
    the lens and eliminates the beams; the steel bezel stays untouched.
    """
    if phase not in range(5):
        raise ValueError(f"Unknown spot phase {phase}")
    x0,y0,w,h=box
    source=reference.convert("RGB")
    if w!=64 or h!=54:
        raise ValueError("Approved spotlight must retain its 64x54 tile")
    pic=source.crop((x0,y0,x0+w,y0+h))
    if phase==1:
        return pic  # exact, pixel-for-pixel owner-approved ON rendering
    px=pic.load()
    if phase==0:
        # Draw on the SAME approved metal casing. Only remove the light beams
        # and luminous central glass, not the casing or the button background.
        for yy in range(35,h):
            l=source.getpixel((x0+2,y0+yy))
            r=source.getpixel((x0+w+2,y0+yy))
            for xx in range(6,w-5):
                blend=(xx-6)/max(1,w-11)
                navy=_blend(l,r,blend)
                # Fully replace the colored emission; retain soft original
                # edge reflections at the outside of the circular aperture.
                fade=min(1.,(xx-5)/4.,(w-5-xx)/4.,(yy-34)/4.)
                px[xx,yy]=_blend(px[xx,yy],navy,fade)
        d=ImageDraw.Draw(pic)
        d.ellipse((10,15,54,38),fill=(43,55,67),outline=(125,139,145),width=2)
        d.ellipse((14,18,50,35),fill=(18,30,40),outline=(80,99,113),width=1)
        d.arc((15,18,48,34),192,346,fill=(122,144,157),width=2)
        return pic
    # The three ON animation phases use the IDENTICAL approved steel ring
    # with a very small warm pulse, but no rebuilt geometry or square patch.
    delta={2:5,3:11,4:4}[phase]
    for yy in range(17,h):
        for xx in range(7,w-7):
            r,g,b=px[xx,yy]
            if r>115 and g>100 and b<g*.96 and r>=g*.90:
                px[xx,yy]=(min(255,r+delta),min(255,g+delta//2),b)
    return pic


def alarm_tile(reference: Image.Image, active: bool) -> Image.Image:
    """Preserve the owner's original blue Alertes button and green triangle.

    The APPROVED-LEFT source already depicts the normal GREEN warning
    triangle. Only turn the original triangle RED when a real alarm exists.
    No recoloring of text, border, surface or neighbouring buttons.
    """
    tile=reference.crop((220,382,400,448)).convert("RGB")
    if not active:
        return tile
    px=tile.load()
    for y in range(8,62):
        for x in range(10,78):
            r,g,b=px[x,y]
            hue,sat,v=colorsys.rgb_to_hsv(r/255,g/255,b/255)
            if (g>r*1.08 and g>b*.92 and sat>.15
                    and .18<hue<.57):
                nr,ng,nb=colorsys.hsv_to_rgb(.002,max(.54,sat),v)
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


def original_control_switch(reference: Image.Image, name: str, enabled: bool,
                            x: int, y: int, side: int = 32) -> Image.Image:
    """One of the four ORIGINAL controls, with only its real-state glow changed.

    Use a crop of the approved LEFT illustration at the ORIGINAL touch
    coordinates. Do not paste a generic replacement button over the casing:
    that previously painted false red/green dots outside the blue capsules,
    blocked the pump, and covered the actual PAC switch.
    """
    # Owner removed the large Filtration capsule, NOT its real power control.
    # The small PAC switch is the owner's exact approved 3-D style: re-use it
    # at filtration instead of inventing a foreign circular/square button.
    donor_box=(589,272,589+side,272+side) if name=="filtration" else (
        x,y,x+side,y+side)
    tile=reference.crop(donor_box).convert("RGB")
    if tile.size!=(side,side):
        raise ValueError(f"{name} switch outside 800x480 artwork")
    if name not in ("filtration","ph","orp","pac"):
        raise ValueError(f"Unknown control: {name}")
    px=tile.load()
    if name in ("filtration","pac"):
        # The approved illustration contains a grey OFF icon. Only when
        # Flow.io confirms ON, recolor the POWER symbol green inside the
        # 32px steel switch; the housing and its round shape are static.
        if enabled:
            for yy in range(side):
                for xx in range(side):
                    dx=xx-16;dy=yy-16
                    if dx*dx+dy*dy > 12*12:
                        continue
                    r,g,b=px[xx,yy]
                    if min(r,g,b)>90 and max(r,g,b)-min(r,g,b)<55:
                        px[xx,yy]=(min(125,r),max(190,g),min(140,b))
    else:
        # The pH/ORP heads show round black switches with cyan rims in the
        # approved drawing. Add an inner green indicator only on real ON.
        # The ring and the rest of the original 32x32 artwork never move.
        if enabled:
            d=ImageDraw.Draw(tile)
            cx=16 if name=="ph" else 16
            cy=16
            d.ellipse((cx-6,cy-6,cx+6,cy+6),
                      fill=(7,52,44),outline=(57,224,145),width=2)
            d.ellipse((cx-3,cy-3,cx+3,cy+3),fill=(59,255,109))
    return tile


def approved_pill_caption(reference: Image.Image, caption: str, enabled: bool,
                          box: tuple[int,int,int,int]) -> Image.Image:
    """State-owned ON/OFF text BELOW the original Filtration/Chauffage pill.

    The approved wallpaper contains sample labels ("ON" and "OFF"). They
    must never be treated as true measurements. Each native atlas image
    covers exactly the sample lettering region, leaving both blue capsules
    and their physical green/grey status LEDs unchanged.
    """
    x,y,w,h=box
    tile=reference.crop((x,y,x+w,y+h)).convert("RGB")
    px=tile.load()
    # Remove the sample glyphs from the actual dark backdrop, with a
    # row-wise interpolation outside the label's central 43 pixels.
    source=tile.copy()
    for yy in range(h):
        if yy < 5:  # Preserve the physical cyan border of the approved pill.
            continue
        c0=source.getpixel((4,yy))
        c1=source.getpixel((w-5,yy))
        for xx in range(5,w-5):
            mix=(xx-5)/max(1,w-10)
            px[xx,yy]=_blend(c0,c1,mix)
    d=ImageDraw.Draw(tile)
    from font_compat import load_font
    text="ON" if enabled else "OFF"
    color=(75,255,110) if enabled else (239,246,255)
    shadow=(5,105,24) if enabled else (53,69,96)
    d.text((w/2+1,15),text,font=load_font(17,bold=True),
           fill=shadow,anchor="mm")
    d.text((w/2,14),text,font=load_font(17,bold=True),
           fill=color,anchor="mm")
    return tile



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
