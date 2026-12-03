"""Corrective 800x480 artwork for Anime Home, sourced from approved pH bezel.

Only used in the derived Anime page; Origin pages and TFT assets are untouched.
"""
import colorsys
from math import hypot, sin, cos, radians
from PIL import Image, ImageDraw
from font_compat import load_font


def font(size, bold=True):
    return load_font(size, bold=bold)


def clean_jars(image):
    """Remove opaque blue/orange plates including square corners and baked glyphs.

    Repaint only liquid within the curved inside walls; the actual artist-drawn
    glass edges, handles, tubes, and highlights remain unchanged.
    """
    src=image.copy()
    for _cx, bounds, top, mid, deep in (
        (161,(137,185,319,361),(6,185,245),(1,131,220),(1,87,164)),
        (243,(219,268,319,361),(255,199,46),(253,139,17),(178,81,6)),
    ):
        left,right,y0,y1=bounds
        for y in range(y0,y1+1):
            v=(y-y0)/(y1-y0)
            if v<.4:
                t=v/.4
                base=tuple(top[k]*(1-t)+mid[k]*t for k in range(3))
            else:
                t=(v-.4)/.6
                base=tuple(mid[k]*(1-t)+deep[k]*t for k in range(3))
            rounding=(max(0,(y-354)/7)**2)*4.0
            for x in range(left,right+1):
                l=left+rounding
                r=right-rounding
                if x<l or x>r:
                    continue
                edge=min(x-l,r-x)
                opacity=max(0,min(1,(edge+1)/3))
                opacity*=max(0,min(1,(y-(y0-2))/4))
                position=(x-l)/max(1,r-l)
                waves=2.2*sin(x*.37+y*.18)+2.5*cos(x*.17-y*.21)
                shade=.92+.13*(1-abs(position-.5)*2)+.11*max(0,(6-edge)/6)
                liquid=tuple(max(0,min(255,round(value*shade+waves))) for value in base)
                old=src.getpixel((x,y))
                image.putpixel((x,y),tuple(
                    round(old[k]*(1-opacity)+liquid[k]*opacity) for k in range(3)))


def pressure(image, ref):
    """Use the REAL 800x480 pH polished bezel at unchanged pressure diameter.

    No baked needle is ever drawn. Pressure data remain separate native values.
    """
    cx,cy=80,250
    actual_ph=ref.crop((109,36,269,196)).resize(
        (120,120),Image.Resampling.LANCZOS)
    ring=actual_ph.copy()
    rp=ring.load()
    # The pH lower half contains its value plaque; mirror only the top rim.
    for y in range(60,120):
        for x in range(120):
            if hypot(x-60,y-60)>50:
                rp[x,y]=actual_ph.getpixel((x,119-y))
    pixels=image.load()
    for y in range(cy-59,cy+60):
        for x in range(cx-59,cx+60):
            if not (0<=x<800 and 0<=y<480):
                continue
            r=hypot(x-cx,y-cy)
            if r>59.4:
                continue
            if r>=50:
                pixels[x,y]=ring.getpixel((x-(cx-60),y-(cy-60)))
            else:
                tint=max(0,1-r/50)
                pixels[x,y]=(round(3+2*tint),round(24+15*tint),round(52+23*tint))
    draw=ImageDraw.Draw(image)
    # Same upper half-circle and broad colored band as pH/ORP.
    for step in range(1001):
        bar=2.5*step/1000
        theta=radians(180+180*bar/2.5)
        for radius in range(39,49):
            x=round(cx+radius*cos(theta))
            y=round(cy+radius*sin(theta))
            sample=actual_ph.getpixel((
                round(60+radius*cos(theta)),round(60+radius*sin(theta))))
            _h,sat,val=colorsys.rgb_to_hsv(*(v/255 for v in sample))
            hue=0.36 if bar<1.2 else 0.095 if bar<2.0 else 0.995
            red,green,blue=colorsys.hsv_to_rgb(hue,max(.8,sat),max(.77,val))
            draw.point((x,y),fill=(round(red*255),round(green*255),round(blue*255)))
    for i in range(6):
        bar=i*.5
        theta=radians(180+180*bar/2.5)
        draw.line((
            round(cx+34*cos(theta)),round(cy+34*sin(theta)),
            round(cx+37*cos(theta)),round(cy+37*sin(theta))
        ),fill=(228,248,255),width=1)
        draw.text((
            round(cx+29*cos(theta)),round(cy+29*sin(theta))
        ),f"{bar:g}",font=font(7),fill=(234,247,255),anchor="mm")
    draw.text((cx,265),"Pression",font=font(9),fill=(237,247,255),anchor="mm")
    draw.rounded_rectangle((34,277,126,308),radius=7,
                           fill=(3,29,60),outline=(18,179,229),width=2)
    draw.text((107,294),"bar",font=font(9),fill="white",anchor="mm")


def meter(image):
    """Realistic in-line mechanical water-meter body with ONE native LCD index.

    No blank pH-style dial, no rectangular beige coping splice, no foot/stand.
    The outlet PVC continues to the separate, confirmed-state red valve.
    """
    base=image.copy()
    px=image.load()
    # Recover the curved pool coping from the neighbouring actual artwork.
    for y in range(187,226):
        for x in range(661,786):
            t=(x-661)/124
            donor_y=y+round(17*t)
            donor_x=635+round(10*t)
            sample=base.getpixel((donor_x,min(donor_y,225))) if donor_y<=210 else (2,24,49)
            navy=(2,24,49)
            repaired=tuple(round(sample[k]*(1-t*t)+navy[k]*t*t) for k in range(3))
            seam=max(0.,min(1.,(x-661)/6.,(785-x)/7.))
            native=base.getpixel((x,y))
            px[x,y]=tuple(round(native[k]*(1-seam)+repaired[k]*seam)
                          for k in range(3))
    # Erase complete old meter, cumulative text, circular casing and fake foot.
    src=image.copy()
    for y in range(221,381):
        for x in range(662,793):
            old=src.getpixel((x,y))
            donor=src.getpixel((795,y))
            alpha=min(1.,(x-662)/7.,(792-x)/7.,(y-221)/6.,(380-y)/5.)
            scene=tuple(round(.35*donor[k]+.65*v)
                        for k,v in enumerate((2,24,49)))
            px[x,y]=tuple(round(old[k]*(1-alpha)+scene[k]*alpha)
                          for k in range(3))
    draw=ImageDraw.Draw(image)
    # True horizontal water connection with threaded joints.
    draw.rounded_rectangle((650,259,689,272),radius=4,
                           fill=(47,107,143),outline=(187,219,232),width=2)
    draw.rectangle((652,263,681,265),fill=(26,56,86))
    for x in (666,672,682):
        draw.rounded_rectangle((x,257,x+5,275),radius=2,
                               fill=(133,153,154),outline=(218,229,224),width=1)
    # PVC outlet aligned with the large, confirmed-state valve at x=723.
    draw.rounded_rectangle((717,295,733,379),radius=5,
                           fill=(50,111,138),outline=(183,218,234),width=2)
    draw.line((720,300,720,377),fill=(18,58,81),width=3)
    # Turn the outlet to the right: it is plumbing, not a decorative foot.
    draw.rounded_rectangle((722,364,799,379),radius=4,
                           fill=(50,111,138),outline=(183,218,234),width=2)
    draw.line((735,367,798,367),fill=(18,58,81),width=2)
    draw.rounded_rectangle((712,313,738,320),radius=3,
                           fill=(83,148,167),outline=(210,235,239),width=1)
    # Forged metal housing with a distinct RECTANGULAR readout, not a pH dial.
    draw.rounded_rectangle((672,229,785,307),radius=19,
                           fill=(45,62,70),outline=(8,173,217),width=2)
    for k in range(9):
        col=(round(154-8*k),round(167-8*k),round(174-7*k)) if k<5 else (21,70,100)
        draw.rounded_rectangle((675+k,232+k,782-k,304-k),
                               radius=max(5,16-k),outline=col,width=1)
    draw.rounded_rectangle((683,237,774,299),radius=10,
                           fill=(6,37,67),outline=(55,173,218),width=2)
    draw.ellipse((688,241,702,255),fill=(14,129,195),
                 outline=(194,239,250),width=1)
    draw.polygon(((695,237),(691,245),(699,245)),fill=(14,129,195))
    draw.text((741,243),"COMPTEUR",font=font(8),
              fill=(216,239,251),anchor="mm")
    draw.text((740,254),"À EAU",font=font(8),
              fill=(216,239,251),anchor="mm")
    # Native Nextion tAnIdx overlays this empty window with the REAL index.
    draw.rounded_rectangle((689,262,764,288),radius=4,
                           fill=(2,19,37),outline=(129,201,223),width=2)
    draw.line((696,266,755,266),fill=(25,85,119),width=1)
    draw.text((729,294),"m³",font=font(8),
              fill=(169,208,225),anchor="mm")
    for x,y in ((678,245),(780,245),(680,289),(777,290)):
        draw.ellipse((x-3,y-3,x+3,y+3),
                     fill=(179,192,185),outline=(24,46,61),width=1)
        draw.line((x-2,y,x+2,y),fill=(60,73,75),width=1)
