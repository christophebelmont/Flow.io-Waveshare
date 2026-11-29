#!/usr/bin/env python3
"""Native picture assets for the NX4832K035 7.0.0 reboot page.

Only graphics change: the existing 10-second timer, hold/reset sequence,
and bCancel.down navigation remain owned by pageReboot.nx.
Picture IDs 59-61 are appended after Config's 42-58, never renumbered.
"""
from pathlib import Path
import argparse
import tomllib
from PIL import Image, ImageDraw, ImageFont

S=3
W,H=480,320
NAVY=(4,18,37)
INNER=(7,28,48)
WHITE=(242,250,255)
CYAN=(26,215,252)

def pt(values):
    return tuple(round(v*S) for v in values)

def rr(d, bounds, radius, fill, outline=None, width=1):
    d.rounded_rectangle(pt(bounds),radius=round(radius*S),fill=fill,
                        outline=outline,width=max(1,round(width*S)))

def line(d, points, color, width=1):
    d.line([(round(x*S),round(y*S)) for x,y in points],fill=color,
           width=max(1,round(width*S)),joint="curve")

def ellipse(d, bounds, fill, outline=None, width=1):
    d.ellipse(pt(bounds),fill=fill,outline=outline,width=round(width*S))

def font(size):
    for name in ("DejaVuSans-Bold.ttf",
                 "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                 "C:/Windows/Fonts/arialbd.ttf"):
        try:
            return ImageFont.truetype(name,round(size*S))
        except OSError:
            continue
    raise RuntimeError("DejaVu Sans Bold required for pageReboot 3D sprites")

def power_icon(d,cx,cy):
    """Fixed decorative symbol, not a second touch target."""
    # A tasteful metallic ring with a gap at the top and a short stem.
    bounds=pt((cx-13,cy-13,cx+13,cy+13))
    d.arc(bounds,130,410,fill=(107,214,242),width=3*S)
    line(d,[(cx,cy-17),(cx,cy-1)],WHITE,3)

def background():
    im=Image.new("RGB",(W*S,H*S),NAVY)
    d=ImageDraw.Draw(im)
    line(d,[(12,45),(468,45)],(18,96,132),1)
    line(d,[(50,44),(430,44)],(9,53,79),.7)
    d.text(pt((240,27)),"REDÉMARRAGE",font=font(24),
           fill=WHITE,anchor="mm")
    # Outer panel cast shadow, chromed cyan rim and recessed counter.
    rr(d,(62,76,420,214),15,(0,7,17))
    rr(d,(60,73,420,208),15,(4,61,89),(20,178,225),2)
    rr(d,(64,76,416,204),13,(11,44,70),(109,233,251),1)
    rr(d,(70,82,410,201),11,INNER,(16,83,115),1)
    line(d,[(83,79),(397,79)],(133,247,255),1.2)
    line(d,[(83,198),(397,198)],(3,13,28),2)
    # Symmetric ornamental warning accents sit outside the native labels.
    for cx in (92,388):
        rr(d,(cx-2,110,cx+2,170),2,(19,87,107))
        rr(d,(cx-1,120,cx+1,160),1,(87,211,235))
    # Button section has breathing room and no fake extra controls.
    line(d,[(74,220),(406,220)],(10,52,79),1)
    return im.resize((W,H),Image.Resampling.LANCZOS)

def cancel_button(pressed=False):
    """ONE real native bCancel button, with distinct normal/pressed pictures."""
    w,h=184,64
    im=Image.new("RGB",(w*S,h*S),NAVY)
    d=ImageDraw.Draw(im)
    if pressed:
        dark=(9,63,112);edge=(120,246,255);light=(29,124,186)
        top=4
    else:
        dark=(4,83,152);edge=(25,218,252);light=(31,151,226)
        top=2
    rr(d,(5,6,w-3,h-2),14,(0,7,22))
    rr(d,(2,top,w-4,h-6),14,dark,edge,2)
    rr(d,(6,top+3,w-8,h-10),11,light,(150,240,255),1)
    # Inset lower gradient inside the bevel, protected by a rounded mask.
    rr(d,(9,top+15,w-11,h-12),9,(7,84,154) if not pressed else (5,60,106))
    line(d,[(17,top+7),(w-17,top+7)],(174,245,255) if not pressed else (107,208,240),1.3)
    line(d,[(19,h-13),(w-19,h-13)],(3,28,62),2)
    # Large left-pointing return arrow, no extra button or duplicate pipe.
    d.polygon([pt(p) for p in ((35,31+top),(51,18+top),(51,26+top),
                (66,26+top),(66,37+top),(51,37+top),(51,44+top))],
              fill=(235,252,255))
    line(d,[(54,22+top),(39,31+top)],(91,223,252),1)
    d.text(pt((117,31+top)),"Annuler",font=font(20),
           anchor="mm",fill=WHITE)
    return im.resize((w,h),Image.Resampling.LANCZOS)

def sample_text(im,comp,label,size,color):
    """Preview-only native text approximation, clipped to component bounds."""
    box=(comp["x"],comp["y"],comp["w"],comp["h"])
    layer=Image.new("RGBA",(box[2],box[3]),(0,0,0,0))
    d=ImageDraw.Draw(layer)
    f=ImageFont.truetype("DejaVuSans-Bold.ttf",size)
    d.text((box[2]//2,box[3]//2),label,font=f,
           anchor="mm",fill=(*color,255))
    im.paste(layer,(box[0],box[1]),layer)

def render(source,preview=None):
    dst=source/"pictures"
    dst.mkdir(parents=True,exist_ok=True)
    for ident,fn in ((59,background),(60,lambda:cancel_button(False)),
                     (61,lambda:cancel_button(True))):
        fn().save(dst/f"picture-{ident:04d}.png",optimize=True)
    if preview is not None:
        page=tomllib.loads((source/"pages/pageReboot.page.toml").read_text(encoding="utf-8"))
        comp={c["name"]:c for c in page["component"]}
        image=Image.open(dst/"picture-0059.png").convert("RGB")
        cancel=Image.open(dst/"picture-0060.png").convert("RGB")
        button=comp["bCancel"]
        assert cancel.size==(button["w"],button["h"])
        image.paste(cancel,(button["x"],button["y"]))
        # The sample is the ACTUAL initial native text, not a hardcoded
        # preview-only "10" that could conceal a blank Nextion widget.
        assert comp["t0"]["txt"] == "10", "HMI countdown must be initially visible"
        sample_text(image,comp["t0"],comp["t0"]["txt"],55,WHITE)
        sample_text(image,comp["t1"],"Initialisation",23,(150,225,249))
        preview.parent.mkdir(parents=True,exist_ok=True)
        image.save(preview,optimize=True)
        print("[NEXTION] Reboot preview from exact HMI background/button:",preview)
    print("[NEXTION] Generated pageReboot pictures 59..61.")

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--source",type=Path,required=True)
    p.add_argument("--preview",type=Path)
    a=p.parse_args()
    render(a.source,a.preview)
