#!/usr/bin/env python3
"""Approved 480x320 Functions look: original ON/OFF picture IDs 24..41 and
one centered Home, picture 63 for background; no UART/UDP protocol changes.
All pictures are generated in the build scratch tree, never tracked binaries.
Active sprites have fixed per-function neon accents and static halos to avoid flicker.
"""
from pathlib import Path
import argparse, math, tomllib
from PIL import Image, ImageDraw, ImageFont

S=3
W,H=480,320
NAVY=(4,18,37)
WHITE=(243,250,255)
CYAN=(16,202,248)
GREEN=(56,247,139)
# Per-function fluorescent accents. OFF sprites are deliberately untouched.
# 16-bit RGB565 conversion retains strong saturation and luminance on NX4832.
ON_ACCENTS={
    "filtration":(56,255,140),   # neon green
    "orp":(25,232,255),          # electric cyan
    "ph":(133,228,255),         # ice blue
    "pump-ph":(255,221,61),     # warm golden yellow
    "pump-chlore":(255,137,53), # vivid orange
    "winter":(113,200,255),     # arctic blue
    "light":(255,243,112),      # radiant yellow-white
    "robot":(39,255,211),       # neon turquoise
}
KINDS=("filtration","orp","ph","pump-ph","pump-chlore","winter","light","robot")
CAPTIONS={"filtration":"Auto Filtration","orp":"Auto ORP","ph":"Auto pH",
          "pump-ph":"Pompe pH","pump-chlore":"Pompe Chlore","winter":"Hivernage",
          "light":"Éclairage","robot":"Robot"}

def font(size,bold=True):
    names=("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
           "C:/Windows/Fonts/arialbd.ttf" if bold else "C:/Windows/Fonts/arial.ttf",
           "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf")
    for name in names:
        try: return ImageFont.truetype(name,size*S)
        except OSError: continue
    raise RuntimeError("DejaVu Sans/Arial TTF needed for Functions assets")

def sc(b): return tuple(round(v*S) for v in b)
def line(d,coords,c,w=1):
    d.line([(round(x*S),round(y*S)) for x,y in coords],fill=c,width=max(1,round(w*S)),joint="curve")
def ellipse(d,b,fill,outline=None,w=1):
    d.ellipse(sc(b),fill=fill,outline=outline,width=max(1,round(w*S)))
def rr(d,b,r,fill,outline=None,w=1):
    d.rounded_rectangle(sc(b),radius=round(r*S),fill=fill,outline=outline,width=max(1,round(w*S)))
def txt(d,xy,label,size,color=WHITE,anchor="mm"):
    d.text(sc(xy),label,font=font(size),fill=color,anchor=anchor,
           stroke_width=round(.3*S),stroke_fill=(9,22,44))
def gradient(w,h,top,bottom):
    im=Image.new("RGB",(w*S,h*S));d=ImageDraw.Draw(im)
    for y in range(h*S):
        t=y/max(1,h*S-1);t=.5-.5*math.cos(math.pi*t)
        c=tuple(round(a*(1-t)+b*t) for a,b in zip(top,bottom))
        d.line((0,y,w*S,y),fill=c)
    return im

def bezel(d,cx,cy,r,on,accent=None):
    c=(accent or (88,242,161)) if on else (51,176,232)
    ellipse(d,(cx-r,cy-r+1,cx+r,cy+r+1),(0,9,24),(4,38,64),2)
    ellipse(d,(cx-r,cy-r,cx+r,cy+r),(2,51,86),c,2)
    ellipse(d,(cx-r+4,cy-r+4,cx+r-4,cy+r-4),(5,30,57),(85,176,215))
    ellipse(d,(cx-r+7,cy-r+7,cx+r-7,cy+r-7),
            (10,67,103) if on else (12,48,81))
    d.arc(sc((cx-r+4,cy-r+4,cx+r-4,cy+r-4)),195,335,
          fill=(197,248,255),width=2*S)

def waves(d,cx,cy):
    for y in (cy+4,cy+8):
        line(d,[(cx-22,y),(cx-14,y-3),(cx-6,y),(cx+2,y-3),
                (cx+10,y),(cx+18,y-3),(cx+22,y)],(12,194,249),2.2)

def icon(d,kind,cx,cy,on):
    if kind=="filtration":
        rr(d,(cx-25,cy-7,cx-17,cy+10),3,(76,162,200),(194,243,250))
        rr(d,(cx+17,cy-7,cx+25,cy+10),3,(76,162,200),(194,243,250))
        rr(d,(cx-17,cy+13,cx+17,cy+18),2,(112,150,168),(231,247,255))
        bezel(d,cx,cy,20,on,ON_ACCENTS["filtration"] if on else None)
        for deg in (0,120,240):
            a=math.radians(deg);ux,uy=math.cos(a),math.sin(a);px,py=-uy,ux
            points=[(cx+ux*2+px*2,cy+uy*2+py*2),
                    (cx+ux*13+px*5,cy+uy*13+py*5),
                    (cx+ux*15-px*6,cy+uy*15-py*6),
                    (cx+ux*4-px*2,cy+uy*4-py*2)]
            d.polygon([sc(p) for p in points],
                      fill=(240,253,255) if on else (25,192,248))
        ellipse(d,(cx-4,cy-4,cx+4,cy+4),(241,246,249),(51,116,146))
    elif kind in ("orp","ph"):
        rr(d,(cx-2,cy-14,cx+26,cy+11),4,
           (11,92,123) if on else (8,41,71),
           ON_ACCENTS[kind] if on else (143,220,241))
        txt(d,(cx+12,cy-1),"ORP" if kind=="orp" else "pH",13)
        line(d,[(cx-21,cy-15),(cx-7,cy+12)],
             (246,254,255) if on else (168,222,239),5)
        line(d,[(cx-22,cy-15),(cx-8,cy+11)],
             ON_ACCENTS[kind] if on else (6,125,179),2)
        ellipse(d,(cx-24,cy-19,cx-16,cy-12),(206,237,251),(76,140,175))
        waves(d,cx,cy+11)
        d.arc(sc((cx+8,cy-24,cx+35,cy+4)),210,495,
              fill=GREEN if on else (76,201,133),width=3*S)
    elif kind in ("pump-ph","pump-chlore"):
        accent=(ON_ACCENTS[kind] if on else
                ((240,199,44) if kind=="pump-ph" else (247,107,48)))
        rr(d,(cx-18,cy-22,cx+18,cy+18),5,
           (207,224,237) if on else (114,143,166),
           (255,255,255) if on else (227,240,249),2)
        rr(d,(cx-12,cy-27,cx+12,cy-20),3,accent,(252,244,218))
        ellipse(d,(cx-15,cy-17,cx+15,cy+13),(5,46,74),(221,230,240),2)
        for deg in (0,120,240):
            a=math.radians(deg);ex=cx+8*math.cos(a);ey=cy-2+8*math.sin(a)
            ellipse(d,(ex-6,ey-6,ex+6,ey+6),accent,
                    (255,255,255) if on else (255,239,193))
        ellipse(d,(cx-3,cy-5,cx+3,cy+1),(43,64,76),(215,224,225))
        for px in (-8,8):rr(d,(cx+px-2,cy+18,cx+px+2,cy+23),1,accent)
    elif kind=="winter":
        for deg in range(0,180,60):
            a=math.radians(deg);ux,uy=math.cos(a),math.sin(a);px,py=-uy,ux
            line(d,[(cx-22*ux,cy-22*uy),(cx+22*ux,cy+22*uy)],
                 ON_ACCENTS["winter"] if on else (10,139,220),4)
            line(d,[(cx-22*ux,cy-22*uy),(cx+22*ux,cy+22*uy)],(196,244,255),2.4)
            for k in (-1,1):
                ex,ey=cx+k*17*ux,cy+k*17*uy
                for sign in (-1,1):
                    line(d,[(ex,ey),(ex-k*6*ux+sign*5*px,
                                    ey-k*6*uy+sign*5*py)],(183,239,255),1.6)
        ellipse(d,(cx-3,cy-3,cx+3,cy+3),WHITE)
    elif kind=="light":
        bezel(d,cx,cy,23,on,ON_ACCENTS["light"] if on else None)
        ellipse(d,(cx-17,cy-17,cx+17,cy+17),
                (224,158,45) if on else (113,84,38),
                (255,255,218) if on else (249,230,144),2)
        for deg in range(0,360,45):
            a=math.radians(deg);x=cx+10*math.cos(a);y=cy+10*math.sin(a)
            ellipse(d,(x-3.5,y-3.5,x+3.5,y+3.5),(255,237,126))
        ellipse(d,(cx-5,cy-5,cx+5,cy+5),
                (255,255,255) if on else (255,247,190))
        waves(d,cx,cy+14)
    elif kind=="robot":
        rr(d,(cx-23,cy-9,cx+23,cy+16),10,
           (90,245,220) if on else (27,153,210),
           (247,255,255) if on else (196,248,255),2)
        rr(d,(cx-16,cy-18,cx+14,cy+2),10,
           (38,166,182) if on else (10,97,163),
           (255,255,255) if on else (200,250,255))
        for x in (cx-23,cx+15):
            rr(d,(x,cy-2,x+8,cy+18),4,(39,61,83),(147,207,225))
            for y in (cy+2,cy+8,cy+14):
                line(d,[(x+2,y),(x+6,y)],(27,162,214),1.4)
        waves(d,cx,cy+8)

def make_sprite(kind,on,w=112,h=92):
    im=gradient(w,h,(2,40,67),(3,21,45));d=ImageDraw.Draw(im)
    # Keep OFF pixels and layout exactly as before. ON sprites get an accent
    # specific to each function, a luminous bevel, and a soft *static* halo.
    accent=ON_ACCENTS[kind] if on else GREEN
    trim=accent if on else CYAN
    rr(d,(1,4,w-2,h-2),12,(0,8,24))
    rr(d,(1,1,w-2,h-5),12,(6,74,63) if on else (3,54,93),trim,2)
    rr(d,(4,4,w-5,h-8),10,(5,64,59) if on else (5,52,84),
       (152,255,190) if on else (147,231,251))
    rr(d,(7,8,w-8,h-12),8,(9,59,61) if on else (7,53,86))
    line(d,[(13,7),(w-13,7)],(178,255,204) if on else (158,239,255),1.2)
    line(d,[(14,h-14),(w-14,h-14)],(0,12,30),1.8)
    if on:
        # Composite an anti-aliased, clipped 3D halo BEHIND the icon. No
        # additional animated HMI pictures, timers, or repaint events.
        glow=Image.new("RGBA",im.size,(0,0,0,0))
        gd=ImageDraw.Draw(glow)
        cx,cy=w/2,35
        for radius,alpha in ((40,21),(34,31),(28,42),(22,50)):
            ellipse(gd,(cx-radius,cy-radius,cx+radius,cy+radius),
                    (*accent,alpha))
        clip=Image.new("L",im.size,0)
        cd=ImageDraw.Draw(clip)
        rr(cd,(8,9,w-9,h-13),8,255)
        from PIL import ImageChops
        glow.putalpha(ImageChops.multiply(glow.getchannel("A"),clip))
        im=Image.alpha_composite(im.convert("RGBA"),glow).convert("RGB")
        d=ImageDraw.Draw(im)
        # Precise neon arc behind the pictogram; confined to the card body.
        d.arc(sc((cx-29,cy-29,cx+29,cy+29)),205,335,
              fill=(240,255,255),width=2*S)
    icon(d,kind,w/2,36,on)
    caption=CAPTIONS[kind];size=13
    while size>10 and d.textbbox((0,0),caption,font=font(size))[2]>S*(w-11):
        size-=1
    txt(d,(w/2,76),caption,size)
    if on:
        # A small luminous marker and label underline make the state obvious
        # even after RGB565 quantisation and from a distance.
        line(d,[(22,86),(w-22,86)],accent,1.7)
        ellipse(d,(w-16,10,w-8,18),(250,255,255),accent,1.4)
        ellipse(d,(w-14,12,w-10,16),accent)
    else:
        ellipse(d,(w-15,11,w-9,17),(89,111,125),(121,157,179))
    return im.resize((w,h),Image.Resampling.LANCZOS)

def make_home(pressed=False,w=128,h=43):
    im=gradient(w,h,(1,26,52),(0,11,28));d=ImageDraw.Draw(im)
    rr(d,(3,5,w-2,h-1),10,(0,7,21))
    rr(d,(1,2,w-3,h-4),9,(3,55,90) if pressed else (4,87,148),CYAN,2)
    rr(d,(4,4,w-6,h-7),8,(5,73,125) if pressed else (7,113,174),(173,247,255))
    rr(d,(6,15,w-8,h-8),6,(3,48,92) if pressed else (4,56,107))
    cx=w/2
    d.polygon([sc(p) for p in ((cx-10,15),(cx,5),(cx+10,15),(cx+7,17),
                               (cx+7,26),(cx-7,26),(cx-7,17))],fill=WHITE)
    rr(d,(cx-2,19,cx+2,26),1,(11,105,159))
    txt(d,(cx,32),"Home",12)
    return im.resize((w,h),Image.Resampling.LANCZOS)

def make_background():
    im=gradient(W,H,NAVY,(3,29,55));d=ImageDraw.Draw(im)
    d.rectangle(sc((0,0,W,28)),fill=NAVY)
    for y in (27,29):
        line(d,[(0,y),(480,y)],(2,81,119) if y==27 else (8,170,219),.7)
    for offset in (0,4):
        line(d,[(10,16+offset),(18,11+offset),(26,16+offset),
                (34,11+offset),(41,14+offset)],(28,219,251),2.2)
    txt(d,(52,16),"flow.io",19,anchor="lm")
    line(d,[(22,44),(157,44)],(20,191,244))
    line(d,[(328,44),(458,44)],(20,191,244))
    for x in (174,183):
        for y in (34,43):rr(d,(x,y,x+7,y+7),1,(192,239,254))
    txt(d,(256,44),"Fonctions",21)
    line(d,[(0,262),(480,262)],(24,181,219))
    return im.resize((W,H),Image.Resampling.LANCZOS)

def render(source,preview=None,preview_on=None):
    dst=source/"pictures";dst.mkdir(parents=True,exist_ok=True)
    for i,kind in enumerate(KINDS):
        for state in range(2):
            make_sprite(kind,bool(state)).save(dst/f"picture-{24+2*i+state:04d}.png",optimize=True)
    make_home(False).save(dst/"picture-0040.png",optimize=True)
    make_home(True).save(dst/"picture-0041.png",optimize=True)
    make_background().save(dst/"picture-0063.png",optimize=True)
    if preview is None:return
    page=tomllib.loads((source/"pages/pageHomeSwtch.page.toml").read_text(encoding="utf-8"))
    c={x["name"]:x for x in page["component"]}
    im=Image.open(dst/"picture-0063.png").convert("RGB")
    on={"btAuto","btAutoPH","btLight"}
    for name in ("btAuto","btAutoORP","btAutoPH","btPHPump",
                 "btWinter","btLight","btRobot","btCHLPump"):
        obj=c[name];sprite=Image.open(dst/(obj["pic2" if name in on else "pic"]+".png")).convert("RGB")
        assert sprite.size==(obj["w"],obj["h"]),(name,sprite.size)
        im.paste(sprite,(obj["x"],obj["y"]))
    home=c["pHomeIcon"];sprite=Image.open(dst/(home["pic"]+".png")).convert("RGB")
    assert sprite.size==(home["w"],home["h"])
    im.paste(sprite,(home["x"],home["y"]))
    # Preview-only stand-ins for native live RTC and RSSI.
    d=ImageDraw.Draw(im)
    f=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",14)
    d.text((232,15),"29/11/26",font=f,fill=WHITE,anchor="mm")
    d.text((349,15),"10:21",font=f,fill=WHITE,anchor="mm")
    for i,(rgb,h) in enumerate(zip(((246,78,82),(255,155,49),(250,221,52),
                                    (121,227,70),(32,217,115)),(6,9,12,15,18))):
        d.rounded_rectangle((432+i*8,23-h,437+i*8,23),radius=1,
                            fill=rgb if i<4 else (47,72,91))
    preview.parent.mkdir(parents=True,exist_ok=True)
    im.save(preview,optimize=True)
    if preview_on is not None:
        # Companion QA image: every button ON, using the *exact* native
        # sprites that are compiled into the HMI; Home/header unchanged.
        all_on=im.copy()
        for name in ("btAuto","btAutoORP","btAutoPH","btPHPump",
                     "btWinter","btLight","btRobot","btCHLPump"):
            obj=c[name]
            sprite=Image.open(dst/(obj["pic2"]+".png")).convert("RGB")
            all_on.paste(sprite,(obj["x"],obj["y"]))
        preview_on.parent.mkdir(parents=True,exist_ok=True)
        all_on.save(preview_on,optimize=True)
        print("[NEXTION] Functions all-ON approval preview:",preview_on)
    print("[NEXTION] Functions 480x320 built from exact HMI sprites:",preview)

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--source",type=Path,required=True)
    p.add_argument("--preview",type=Path)
    p.add_argument("--preview-on",type=Path)
    args=p.parse_args()
    render(args.source,args.preview,args.preview_on)
