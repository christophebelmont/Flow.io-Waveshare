#!/usr/bin/env python3
"""Compact RGB565-friendly Nextion dosing pumps: real pH/ORP injection states.

Generated at 3x with Pillow and downsampled once.  Every frame restores its
own full 60x58 background region, preventing residual rotor/pulse pixels.
The atlas xpic caller uses only source rows >= 618, preserving all old IDs.
"""
from __future__ import annotations

import math
from PIL import Image, ImageDraw, ImageFont

NAVY = (4, 18, 37)
DOSER_X_LEFT = 0
DOSER_X_RIGHT = 420
DOSER_Y = 238
DOSER_W = 60
DOSER_H = 58
DOSER_FRAMES = 5                 # 0 idle; frames 1-4 rotating while injecting
DOSER_ATLAS_Y = 618
DOSER_ATLAS_H = DOSER_H
DOSER_ATLAS_W = DOSER_W * DOSER_FRAMES * 2
S = 3

def _font(size: int):
    for name in (
        '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',
        '/usr/share/fonts/truetype/liberation2/LiberationSans-Bold.ttf',
        'DejaVuSans-Bold.ttf',
        'C:/Windows/Fonts/arialbd.ttf',
    ):
        try:
            return ImageFont.truetype(name, size*S)
        except OSError:
            pass
    raise RuntimeError('No bold font available for dosing sprites')

def _poly(d, points, fill):
    d.polygon([(round(x*S), round(y*S)) for x,y in points], fill=fill)

def _line(d, points, fill, width=1.0):
    d.line([(round(x*S),round(y*S)) for x,y in points], fill=fill,
           width=max(1,round(width*S)),joint='curve')

def _rect(d,box,r,fill,outline=None,width=1):
    d.rounded_rectangle(tuple(round(v*S) for v in box),
                        radius=round(r*S),fill=fill,outline=outline,
                        width=max(1,round(width*S)))

def _ellipse(d,box,fill,outline=None,width=1):
    d.ellipse(tuple(round(v*S) for v in box),fill=fill,
              outline=outline,width=max(1,round(width*S)))

def _colors(kind):
    if kind=='pH':
        return dict(body=(233,184,39),bright=(255,224,59),
                    shadow=(106,66,21),rim=(255,236,133),
                    tube=(228,169,18),flash=(255,252,174))
    if kind=='ORP':
        return dict(body=(231,78,42),bright=(255,114,52),
                    shadow=(115,37,35),rim=(255,164,101),
                    tube=(227,65,41),flash=(255,208,129))
    raise ValueError(kind)

def draw_hose(d, path, kind, bright=False):
    """Thin continuous rounded pH/ORP tubing; no metallic staircase.

    Shared by the native gauge tiles, static one-pixel seam, and the five
    dosing tiles, so live gauge redrawing cannot remove the connection.
    """
    if kind not in ('pH','ORP'):
        raise ValueError(kind)
    color=(246,190,36) if kind=='pH' else (243,88,54)
    if not bright:
        color=tuple(round(x*.89) for x in color)
    # A two-colour tube reads cleanly at 480x320, without the old three
    # outlines, bright white trim or large crimp in the middle.
    _line(d,path,(18,33,45),4.6)
    _line(d,path,color,2.7)


# Two genuine underside connections on EACH mini-pump (as on the
# approved reference).  pH: outward injection at x30, vertical suction at
# x48; ORP is mirrored (injection x450, suction x432).  The injection
# hose descends below its collar, makes ONE broad rounded U, rises along
# the outside and curves inward into the gauge at (35, 213).
# Keep the constant-x rising section and a single smooth final bend:
# no extra S-bend or side-mounted pump fitting.
HOSE_NODES = (
    (30,295), (30,299), (28,303), (23,307), (17,307),
    (12,305), (8,300), (8,287), (8,263), (8,251),
    (9,242), (11,237), (15,234), (18,231), (26,222), (35,213),
)
# Four distinct 300ms luminous circulation phases, moving OUT from
# the pump towards its gauge. These are ON the same route as HOSE_NODES:
# 1/2 = lower sprite, 3/4 = native gauge overlay.  Rotation directions
# are separate and must NOT be changed to adjust the product flow.
HOSE_PULSES = ((8,286), (8,250), (18,231), (26,222))


def hose_curve(kind):
    """Catmull-Rom samples a single rounded U and one smooth rising hose."""
    if kind not in ('pH','ORP'):
        raise ValueError(kind)
    pts=HOSE_NODES
    result=[]
    for i in range(len(pts)-1):
        p0=pts[max(0,i-1)]
        p1=pts[i]
        p2=pts[i+1]
        p3=pts[min(len(pts)-1,i+2)]
        for tick in range(10):
            t=tick/10.0
            def cubic(dim):
                a=p0[dim];b=p1[dim];c=p2[dim];d=p3[dim]
                return .5*((2*b)+(-a+c)*t+
                           (2*a-5*b+4*c-d)*t*t+
                           (-a+3*b-3*c+d)*t*t*t)
            x,y=cubic(0),cubic(1)
            result.append((480-x if kind=='ORP' else x,y))
    x,y=pts[-1]
    result.append((480-x if kind=='ORP' else x,y))
    return result


def hose_pulse(kind, phase):
    """Shared four-stage pulse sequence (1..4), pump toward the gauge."""
    if kind not in ('pH','ORP') or not (1<=phase<=4):
        raise ValueError((kind,phase))
    x,y=HOSE_PULSES[phase-1]
    return (480-x if kind=='ORP' else x,y)


def hose_tile_path(kind, screen_x, screen_y):
    return [(x-screen_x,y-screen_y) for x,y in hose_curve(kind)]


def rotor_angle(kind, phase):
    """pH rotates opposite ORP; the already-correct ORP direction is kept."""
    if kind not in ('pH','ORP') or not 0 <= phase < DOSER_FRAMES:
        raise ValueError((kind,phase))
    rotation_sign = -1 if kind=='pH' else 1
    return 0 if phase==0 else rotation_sign*(phase-1)*math.pi/6


def _tube_path(d, side, col, bright=False):
    """The lower curved hose segment is clipped to the 60x58 doseur tile."""
    screen_x=DOSER_X_LEFT if side=='pH' else DOSER_X_RIGHT
    draw_hose(d,hose_tile_path(side,screen_x,DOSER_Y),side,bright=bright)

def _paint_pump(base: Image.Image, kind: str, phase: int):
    """Return one independent 60x58 frame, already composited on the base."""
    if not 0 <= phase < DOSER_FRAMES:
        raise ValueError(phase)
    c=_colors(kind)
    im=base.resize((DOSER_W*S,DOSER_H*S),Image.Resampling.NEAREST).convert('RGBA')
    d=ImageDraw.Draw(im)
    mirror=kind=='ORP'
    cx=21 if mirror else 39
    tube=(c['tube'] if phase else tuple(round(v*.66) for v in c['tube']))
    _tube_path(d,kind,tube,phase!=0)

    # Pump foot, dark cast shadow and stainless outer body.
    _ellipse(d,(cx-19,51,cx+21,59),(1,8,19,255))
    _rect(d,(cx-18,8,cx+18,51),7,(57,69,76),(235,240,231),1.2)
    _rect(d,(cx-16,9,cx+16,49),6,(172,177,177),(245,242,219),0.8)
    _rect(d,(cx-14,13,cx+14,47),5,(100,110,115),(215,223,225),0.6)
    _line(d,[(cx-12,17),(cx-12,42)],(246,245,225),1.3)

    # Yellow pH or red-orange ORP motor cap; bright only while injecting.
    lid=c['bright'] if phase else tuple(round(v*.77) for v in c['body'])
    _rect(d,(cx-11,1,cx+11,12),3,lid,c['rim'],1)
    _rect(d,(cx-9,3,cx+9,9),2,c['shadow'],(248,226,181),0.6)
    for yy in (5,7):
        _line(d,[(cx-7,yy),(cx+7,yy)],c['body'],0.75)

    # Recessed circular peristaltic head and four metal bolts.
    _ellipse(d,(cx-16,15,cx+16,47),(190,198,197),(241,246,236),1.6)
    _ellipse(d,(cx-13,18,cx+13,44),(33,46,54),c['rim'],1.2)
    _ellipse(d,(cx-11,20,cx+11,42),(8,18,29),(96,110,120),1.0)
    for dx in (-13,13):
        for dy in (-13,13):
            _ellipse(d,(cx+dx-1.6,31+dy-1.6,cx+dx+1.6,31+dy+1.6),
                     (222,191,134),(59,72,83),0.6)
    # Distinct three-leaf rotor positions with a small steel core.
    angle=rotor_angle(kind,phase)
    for blade in range(3):
        t=angle+blade*2*math.pi/3-math.pi/2
        bx=cx+5.9*math.cos(t);by=31+5.9*math.sin(t)
        _ellipse(d,(bx-3.1,by-4.1,bx+3.1,by+4.1),
                 c['body'] if phase else (122,126,126),
                 c['rim'] if phase else (174,170,152),0.6)
    _ellipse(d,(cx-2.8,28.2,cx+2.8,33.8),(212,222,221),(29,65,78),0.8)
    _ellipse(d,(cx-1.1,30,cx+1.1,32),(36,57,67))

    # TWO physical ports, BOTH below each mini-pump, never on its top.
    # The injection hose emerges from the inner bottom port at x30 (pH),
    # and makes its small vertical drop / rounded U outside this sprite.
    # The separate suction hose goes straight down from x48 (pH).
    _rect(d,(cx-17,47,cx+17,54),2,(96,109,113),(218,231,225),1)
    _line(d,[(cx-14,49),(cx+14,49)],(251,248,225),.7)
    _line(d,[(cx-19,55),(cx+19,55)],(68,79,87),1.7)
    _line(d,[(cx-16,53),(cx+16,53)],(225,229,212),.9)
    for offset in (-9,9):
        _rect(d,(cx+offset-2,52,cx+offset+2,58),1,
              (194,204,205),(63,87,99),.65)

    # Tiny legible local 3.5" label; static and dynamic frames are identical.
    label='pH' if kind=='pH' else 'ORP'
    d.text((round(cx*S),round(43*S)),label,anchor='mm',
           font=_font(8 if kind=='ORP' else 10),
           fill=(246,252,255),stroke_width=S,
           stroke_fill=(5,25,48))

    # Four stages for the ENTIRE serpentine without more atlas frames:
    # phase 1/2 = lower hose from the pump upwards (sprite highlight);
    # phase 3/4 = upper hose toward the gauge (native Nextion circles).
    # Inactive = phase 0: a completely stationary rotor and no pulse.
    if 1<=phase<=2:
        screen_x=DOSER_X_LEFT if kind=='pH' else DOSER_X_RIGHT
        x,y=hose_pulse(kind,phase)
        x-=screen_x
        y-=DOSER_Y
        _ellipse(d,(x-3.1,y-3.1,x+3.1,y+3.1),(*c['flash'],255))
        _ellipse(d,(x-1.3,y-1.3,x+1.3,y+1.3),(255,255,242,255))
    return im.convert('RGB').resize((DOSER_W,DOSER_H),
                                   Image.Resampling.LANCZOS)

def doser_frame(bg: Image.Image, kind: str, phase: int):
    left=kind=='pH'
    x=DOSER_X_LEFT if left else DOSER_X_RIGHT
    crop=bg.crop((x*S,DOSER_Y*S,(x+DOSER_W)*S,
                  (DOSER_Y+DOSER_H)*S))
    return _paint_pump(crop,kind,phase)

def atlas_x(kind: str, phase: int):
    if kind not in ('pH','ORP') or not (0<=phase<DOSER_FRAMES):
        raise ValueError((kind,phase))
    return (0 if kind=='pH' else DOSER_W*DOSER_FRAMES)+phase*DOSER_W
