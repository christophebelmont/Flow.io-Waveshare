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
    """Owner-approved round aluminium water counter with 9-digit live index.

    The ROUND body uses the original scale and centre (723,266), while only the
    black reading window extends by a few pixels beyond either side of the rim,
    like the pH and pressure cartouches. Units are litres (L), not m³.
    Connected upstream silver pipe and downstream valve remain in place.
    """
    base=image.copy()
    px=image.load()
    # Restore the original curved coping without making a rectangular ledge.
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
    # Clear the now-rejected rectangular meter, cumulative label and fake foot.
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
    d=ImageDraw.Draw(image)
    cx,cy=723,266
    # Inlet from PAC: steel threaded couplers and continuous light-blue pipe.
    d.rounded_rectangle((648,259,677,273),radius=5,
                        fill=(53,105,143),outline=(194,224,237),width=2)
    d.line((648,263,675,263),fill=(34,71,107),width=2)
    for x in (652,659,669):
        d.rounded_rectangle((x,256,x+4,276),radius=2,
                            fill=(115,149,173),outline=(233,243,248),width=1)
    # Downstream PVC is behind the meter and precisely under its centreline.
    d.rounded_rectangle((716,310,730,379),radius=5,
                        fill=(52,111,138),outline=(187,218,231),width=2)
    d.line((719,314,719,377),fill=(23,72,97),width=2)
    d.rounded_rectangle((723,365,799,379),radius=4,
                        fill=(52,111,138),outline=(181,220,236),width=2)
    d.line((733,368,798,368),fill=(25,70,97),width=2)
    # 3D circular steel/aluminium casing: glossy, not a hollow pH-copy dial.
    import math
    for y in range(208,325):
        for x in range(665,782):
            radius=math.hypot(x-cx,y-cy)
            if radius>57:
                continue
            angle=math.atan2(y-cy,x-cx)
            highlight=.5+.5*math.cos(angle+2.10)
            if radius>55:
                rgb=(round(125+110*highlight),round(149+87*highlight),
                     round(170+70*highlight))
            elif radius>52:
                rgb=(round(18+20*highlight),round(163+63*highlight),
                     round(202+50*highlight))
            elif radius>49:
                rgb=(round(92+125*highlight),round(120+99*highlight),
                     round(137+95*highlight))
            elif radius>46:
                rgb=(round(23+29*highlight),round(49+48*highlight),
                     round(73+51*highlight))
            else:
                t=max(0,1-radius/47)
                rgb=(round(2+2*t),round(22+10*t),round(47+20*t))
            px[x,y]=rgb
    d.arc((669,212,777,320),205,334,fill=(240,254,255),width=2)
    d.arc((672,215,774,317),4,172,fill=(52,172,206),width=2)
    for angle in (30,145,220,315):
        th=math.radians(angle)
        x=round(cx+53*math.cos(th))
        y=round(cy+53*math.sin(th))
        d.ellipse((x-2,y-2,x+2,y+2),fill=(210,225,230),
                  outline=(46,76,93),width=1)
    d.text((cx,229),"Compteur",font=font(10),
           fill=(231,244,251),anchor="mm")
    d.text((cx,240),"à eau",font=font(9),
           fill=(231,244,251),anchor="mm")
    # Digital window extends beyond the ring on left/right, as requested.
    d.rounded_rectangle((666,253,780,283),radius=8,
                        fill=(2,17,34),outline=(32,201,246),width=2)
    d.line((680,256,765,256),fill=(33,112,150),width=1)
    # Delicate cyan water symbol below the dynamic index.
    for offset in (0,5):
        points=[(683,295+offset),(694,292+offset),(704,296+offset),
                (713,292+offset),(724,296+offset),(734,293+offset),
                (746,296+offset),(759,293+offset)]
        d.line(points,fill=(38,193,248),width=2,joint="curve")
    d.text((cx,314),"L",font=font(10),
           fill=(230,249,255),anchor="mm")
