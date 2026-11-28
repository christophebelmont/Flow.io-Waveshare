#!/usr/bin/env python3
"""Rebuild glossy Nextion Home pictures from nxwright source (480x320 only).

HomeGaugepic atlas (logical picture #3): one 190x190 pH dial at (0,0)
and one 190x190 ORP dial at (190,0), green/red 112x52 alarm-button
states at x=390/510, a 480x320 background at y=190, five 70x70
pressure rings and eleven 42x42 turbine phases at y=510, and five
43x38 RSSI icons at y=580. Size 812x618. The background stays NAVY
except for two user-approved thin cyan header separators.
The needles remain dynamic Nextion draw commands, never baked into the dial.
tmAnim.timer stays at 50ms; the ring redraws only if pressure status changes
while a separate, shared 10-phase core animates on every tick.
The native tProp component/IDs and ESP32 serial protocol remain unchanged.
"""
from __future__ import annotations

import argparse
import hashlib
import math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageFilter
from render_nx_dosers import (DOSER_ATLAS_Y, DOSER_ATLAS_H, DOSER_FRAMES,
    DOSER_W, DOSER_H, DOSER_X_LEFT, DOSER_X_RIGHT, DOSER_Y,
    doser_frame, atlas_x)

S=3
NAVY=(4,18,37)
WHITE=(245,251,255)
AQUA=(5,211,247)
FONTS=('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',
       '/usr/share/fonts/truetype/liberation2/LiberationSans-Bold.ttf',
       'C:/Windows/Fonts/arialbd.ttf','DejaVuSans-Bold.ttf')


def font(n):
    for candidate in FONTS:
        try: return ImageFont.truetype(candidate,n*S)
        except OSError: pass
    raise RuntimeError('No vector font available for Nextion rendering')


def preview_font(n):
    # Preview is rendered at 480x320, not at the supersampled 3x scale.
    # Use the same portable font choices as the production atlas renderer.
    for candidate in FONTS:
        try: return ImageFont.truetype(candidate,n)
        except OSError: pass
    raise RuntimeError('No vector font available for Nextion preview')


def text(d,value,x,y,n,color=WHITE,anchor='mm'):
    d.text((round(x*S),round(y*S)),str(value),fill=color,font=font(n),anchor=anchor)


def line(d,points,color,width=1):
    d.line([(round(x*S),round(y*S)) for x,y in points],
           fill=color,width=max(1,round(width*S)),joint='curve')


def halo(im,painter,blur=4):
    overlay=Image.new('RGBA',im.size,(0,0,0,0))
    painter(ImageDraw.Draw(overlay))
    return Image.alpha_composite(im,overlay.filter(ImageFilter.GaussianBlur(blur*S)))


def panel(im,coords,r,fill,edge):
    rect=tuple(round(q*S) for q in coords)
    # Solid panel with no blurred halo: much smaller Nextion bitmap.
    ImageDraw.Draw(im).rounded_rectangle(rect,radius=r*S,fill=(*fill,255),
                                          outline=(*edge,255),width=S)
    return im


def button_3d(image, box, label, icon, variant='blue'):
    """One seamless rounded 3D button: gradient is clipped beneath its bevel."""
    x0,y0,x1,y1=box
    palettes={
        'blue':((2,36,82),(9,92,181),(24,184,255)),
        'green':((0,60,27),(3,150,44),(58,255,86)),
        'red':((75,8,21),(172,17,42),(255,76,102)),
    }
    dark,body,edge=palettes[variant]
    d=ImageDraw.Draw(image)
    d.rounded_rectangle(((x0+2)*S,(y0+5)*S,(x1+2)*S,(y1+5)*S),
                        radius=7*S,fill=(0,7,23,255))
    # Compose the polished face separately so straight gradient scanlines
    # never escape the rounded mask into the corners (physical HMI bug).
    w,h=(x1-x0)*S,(y1-y0)*S
    face=Image.new('RGBA',(w,h),(0,0,0,0))
    fg=ImageDraw.Draw(face)
    for yy in range(h):
        ratio=yy/max(1,h-1)
        light=(1.03-0.65*ratio)
        col=tuple(max(0,min(255,round(v*light+q*(1-ratio)*.18)))
                  for v,q in zip(body,edge))
        fg.line((0,yy,w-1,yy),fill=(*col,255))
    mask=Image.new('L',(w,h),0)
    ImageDraw.Draw(mask).rounded_rectangle((0,0,w-1,h-1),
                                            radius=7*S,fill=255)
    image.paste(face,(x0*S,y0*S),mask)
    d=ImageDraw.Draw(image)
    d.rounded_rectangle((x0*S,y0*S,x1*S,y1*S),radius=7*S,
                        outline=(*edge,255),width=2*S)
    d.line(((x0+10)*S,(y0+5)*S,(x1-10)*S,(y0+5)*S),
           fill=(200,252,255,255) if variant=='blue' else (*edge,255),width=S)
    d.line(((x0+10)*S,(y1-5)*S,(x1-10)*S,(y1-5)*S),
           fill=(0,14,47,255),width=2*S)
    cx=(x0+x1)//2
    iy=y0+18
    if icon=='gear':
        pts=[]
        for i in range(32):
            a=2*math.pi*i/32-math.pi/2
            rad=13 if i%4 in (0,1) else 10
            pts.append(((cx+rad*math.cos(a))*S,(iy+rad*math.sin(a))*S))
        d.polygon(pts,fill=(236,251,255,255))
        d.ellipse(((cx-5)*S,(iy-5)*S,(cx+5)*S,(iy+5)*S),
                  fill=(3,62,132,255))
    elif icon=='grid':
        for dx in (-9,3):
            for dy in (-9,3):
                d.rounded_rectangle(((cx+dx)*S,(iy+dy)*S,
                                     (cx+dx+9)*S,(iy+dy+9)*S),
                                    radius=2*S,fill=(244,253,255,255))
    elif icon=='bell':
        d.pieslice(((cx-11)*S,(iy-11)*S,(cx+11)*S,(iy+8)*S),
                   180,360,fill=(248,253,255,255))
        d.rounded_rectangle(((cx-10)*S,(iy-1)*S,(cx+10)*S,(iy+8)*S),
                            radius=2*S,fill=(249,253,255,255))
        d.ellipse(((cx-3)*S,(iy+8)*S,(cx+3)*S,(iy+13)*S),
                  fill=(247,253,255,255))
        d.ellipse(((cx-2)*S,(iy-13)*S,(cx+2)*S,(iy-9)*S),
                  fill=(247,253,255,255))
    text(d,label,cx,y1-14,12,anchor='mm')


def draw_colored_3d_pump_casing(image):
    """Paint the approved industrial motor housing behind untouched 70x70 rotor.

    Every highlight is deterministic RGB/RGB565-friendly artwork; the actual
    animation ring and ten rotating cores are rendered separately by xpic.
    Both rotor and native 70x70 hotspot remain at x205,y122.
    The rest of the 480x320 background is not touched by this painter.
    """
    X, Y, W, H = 190, 100, 100, 114
    art = Image.new('RGBA', (W*S, H*S), (*NAVY, 255))

    def rect(a, b, c, d):
        return (round((a-X)*S), round((b-Y)*S),
                round((c-X)*S), round((d-Y)*S))

    def ellipse(a, b, c, d, fill, outline=None, width=1):
        ImageDraw.Draw(art).ellipse(rect(a,b,c,d),fill=fill,
                                   outline=outline,width=max(1,round(width*S)))

    def ln(points, color, width=1):
        ImageDraw.Draw(art).line(
            [((x-X)*S,(y-Y)*S) for x,y in points], fill=color,
            width=max(1,round(width*S)),joint='curve')

    def polygon(points, fill, outline=None, width=1):
        vertices=[((x-X)*S,(y-Y)*S) for x,y in points]
        painter=ImageDraw.Draw(art)
        painter.polygon(vertices,fill=fill)
        if outline:
            painter.line(vertices+[vertices[0]],fill=outline,
                         width=max(1,round(width*S)),joint='curve')

    def metal(a,b,c,d,r=0,stops=('#bdc6c7','#777e84','#30363d'),
              edge='#c2c8ca',orient='v',gloss=True,edge_width=1):
        """Mask-clipped 3D metal gradient with specular and recessed edges."""
        nonlocal art
        x0,y0,x1,y1=rect(a,b,c,d)
        width,height=max(1,x1-x0+1),max(1,y1-y0+1)
        mask=Image.new('L',(width,height),0)
        md=ImageDraw.Draw(mask)
        if r:
            md.rounded_rectangle((0,0,width-1,height-1),
                                 radius=r*S,fill=255)
        else:
            md.rectangle((0,0,width-1,height-1),fill=255)
        colors=[tuple(int(s[i:i+2],16) for i in (1,3,5)) for s in stops]
        gradient=Image.new('RGBA',(width,height),(0,0,0,0))
        gd=ImageDraw.Draw(gradient)
        extent=height if orient=='v' else width
        for position in range(extent):
            fraction=position/max(1,extent-1)*(len(colors)-1)
            index=min(len(colors)-2,int(fraction))
            blend=fraction-index
            color=tuple(round(colors[index][j]*(1-blend)+
                              colors[index+1][j]*blend) for j in range(3))
            if orient=='v':
                gd.line((0,position,width-1,position),fill=(*color,255))
            else:
                gd.line((position,0,position,height-1),fill=(*color,255))
        art.paste(gradient,(x0,y0),mask)
        painter=ImageDraw.Draw(art)
        if edge:
            painter.rounded_rectangle(
                (x0,y0,x1,y1),radius=r*S if r else 0,
                outline=edge,width=max(1,round(edge_width*S)))
        if gloss and (c-a)>=7 and (d-b)>=5:
            inset=round(max(r,2)*S)
            painter.line((x0+inset,y0+round(2*S),
                          x1-inset,y0+round(2*S)),
                         fill='#f9f8eb',width=max(1,round(.6*S)))
            painter.line((x0+inset,y1-round(1.6*S),
                          x1-inset,y1-round(1.6*S)),
                         fill='#25272d',width=max(1,round(.7*S)))

    ambient=Image.new('RGBA',art.size,(0,0,0,0))
    ImageDraw.Draw(ambient).ellipse(rect(199,114,282,202),
                                    fill=(221,167,90,35))
    art=Image.alpha_composite(
        art,ambient.filter(ImageFilter.GaussianBlur(2.6*S)))

    # Brushed stainless steel body: graphite shadows, pale aluminium highlights.
    metal(199,116,281,200,12,('#d2d7d4','#889497','#464e56','#222a30'),
          edge='#ccd2cb',edge_width=1.5)
    metal(202,119,278,197,10,('#dddcd4','#a7adb0','#5b6971','#333a44'),
          edge='#eff0dc')
    ellipse(201,119,279,197,None,outline='#e3dbbf',width=.9)
    ellipse(203,121,277,195,None,outline='#3a4651',width=.8)

    # Satin-metal motor fins, dark graphite grooves and bronze end plate.
    metal(261,130,289,192,6,('#c4c6be','#8e9390','#505c61','#2b323a'),
          edge='#d8d6c6',edge_width=1.1)
    metal(267,132,285,188,5,('#aaaead','#555d61','#303841'),
          edge='#b6b9b4')
    for yp in (138,146,154,162,170,178,186):
        ln([(269,yp+1),(283,yp+1)],'#232a30',1.4)
        ln([(269,yp),(282,yp)],'#d0d5ce',.7)
        ln([(270,yp-1),(280,yp-1)],'#f8f2db',.45)
    metal(278,136,283,181,1,('#e9c88f','#b57f4d','#634931'),
          edge='#c7a46d',orient='v',gloss=False,edge_width=.5)

    # Steel pipes, chrome flanges and champagne specular highlights.
    for a,b in ((190,213),(267,290)):
        metal(a,148,b,167,3,('#f5efdd','#9ea8ac','#465761'),
              edge='#c9d1c9',edge_width=.8)
        ln([(a+2,150),(b-2,150)],'#f5f3e8',.7)
        ln([(a+2,165),(b-2,165)],'#333a41',.9)
    for a,b in ((194,204),(276,286)):
        metal(a,143,b,172,3,('#ecebdc','#b3bab7','#5c6569','#363a40'),
              edge='#f3f0e2',orient='h',edge_width=.8)
        ln([(a+2,146),(a+2,169)],'#fffaf0',.8)
        ln([(b-2,145),(b-2,170)],'#252d37',1.0)

    # Four small mounting ears and champagne/steel fasteners.
    for points in (
        [(199,129),(201,121),(209,115),(218,123),(216,130)],
        [(262,123),(271,115),(279,121),(282,129),(275,131)],
        [(199,184),(204,194),(212,200),(218,190),(216,183)],
        [(263,190),(272,200),(279,194),(282,183),(274,182)],
    ):
        polygon(points,fill='#686e70',outline='#e0d9c0',width=.8)
    for cx,cy in ((204,123),(276,123),(204,191),(276,191)):
        ellipse(cx-3.1,cy-3.1,cx+3.1,cy+3.1,
                fill='#41484b',outline='#d7d9d4',width=.8)
        ellipse(cx-1.6,cy-1.7,cx+1.6,cy+1.5,
                fill='#e8b16b',outline='#f4ddaa',width=.4)
        ln([(cx-.8,cy),(cx+.8,cy)],'#745836',.5)

    # Champagne-bronze priming tank and dark steel mounting foot.
    metal(222,107,258,123,4,
          ('#efd6a4','#bc915e','#755238','#433129'),
          edge='#f2d89e')
    metal(223,104,257,110,3,
          ('#fff1cf','#d8b27b','#976c45'),
          edge='#fff4d8',edge_width=.7)
    metal(228,111,252,120,2,
          ('#d1ae77','#9e7448','#4a423b'),
          edge='#e7c894',edge_width=.6)
    for xx in (226,254):
        ellipse(xx-1.0,114.3,xx+1.0,116.3,fill='#f5cb91')
    metal(214,185,266,205,5,
          ('#bbbebc','#727e82','#373b42'),
          edge='#c4cbc7')
    metal(211,200,269,207,2,
          ('#f4ecda','#abb4b2','#535b64'),
          edge='#e1d6b8',edge_width=.7)
    metal(207,205,273,211,2,
          ('#c4c6c0','#767f81','#333940'),
          edge='#c4c8c0',edge_width=.7)
    ln([(211,206),(269,206)],'#f1eee1',.9)
    ln([(210,210),(270,210)],'#282e36',.7)
    for cx in (216,264):
        ellipse(cx-1.5,207,cx+1.5,210,
                fill='#caa274',outline='#492d25',width=.4)

    # The 70x70 ring is NOT part of this static picture: ring_frame() and
    # blade_frame() continue to draw over this casing using normal xpic.
    image.alpha_composite(art,(X*S,Y*S))

def make_background():
    """Visual contract: three genuinely DRAWN 3D buttons, huge round dials,
    centred animated motor and official Flow.io waves. 480x320 only.
    All live values, dynamic needles, alarm state and RSSI are OVERLAYS.
    """
    image=Image.new('RGBA',(480*S,320*S),(*NAVY,255))
    d=ImageDraw.Draw(image)
    # Restrained night-blue stage with illuminated upper edge (no fake data).
    d.line((8*S,39*S,472*S,39*S),fill=(8,90,142,255),width=S)
    d.line((8*S,40*S,472*S,40*S),fill=(2,32,63,255),width=S)
    # Official THREE-WAVE logo cropped from the existing Flow.io website asset.
    logo_path=Path(__file__).resolve().parents[2]/'data/webinterface/logo-flowio.png'
    wave_source=Image.open(logo_path).convert('RGBA')
    if wave_source.width<140 or wave_source.height<40:
        raise ValueError('unexpected official Flow.io wordmark size')
    wave=wave_source.crop((0,0,int(wave_source.width*.42),wave_source.height))
    bbox=wave.getbbox()
    if not bbox:
        raise ValueError('official Flow.io waves are empty')
    wave=wave.crop(bbox)
    # Compact only the logo to reserve room for air temperature alongside
    # the native date, time and the existing colour-coded Wi-Fi icon.
    wave.thumbnail((24*S,25*S),Image.Resampling.LANCZOS)
    image.paste(wave,(7*S,7*S+((25*S-wave.height)//2)),wave)
    d=ImageDraw.Draw(image)
    text(d,'flow',32,20,18,anchor='lm')
    text(d,'.io',73,20,18,(3,205,251),anchor='lm')
    # Exterior temperature is a native live value, with no redundant caption.
    # RTC date, time and air temperature remain live native widgets.
    # Mechanical motor body and aligned plumbing: centre of rotor = x240,y157.
    d.rounded_rectangle((177*S,151*S,303*S,163*S),radius=5*S,
                        fill=(3,64,126,255),outline=(24,171,241,255),width=2*S)
    d.line((177*S,154*S,303*S,154*S),fill=(107,231,255,255),width=2*S)
    d.rounded_rectangle((224*S,103*S,256*S,126*S),radius=4*S,
                        fill=(2,89,158,255),outline=(63,205,251,255),width=2*S)
    d.line((227*S,106*S,253*S,106*S),fill=(190,250,255,255),width=S)
    d.rounded_rectangle((211*S,185*S,269*S,205*S),radius=5*S,
                        fill=(2,52,111,255),outline=(20,174,238,255),width=2*S)
    d.rounded_rectangle((204*S,202*S,276*S,209*S),radius=3*S,
                        fill=(4,112,182,255),outline=(95,230,254,255),width=S)
    # Approved multicolor 3D casing: keep rotor assets, xpic and touch fixed.
    draw_colored_3d_pump_casing(image)
    # Use the user's exact white ladder + cyan waves as pool-temperature
    # artwork. Add a tiny red mercury thermometer INSIDE the water, just to
    # the right of the pool ladder. The last wave passes in front of its bulb.
    pool_icon_path=Path(__file__).resolve().parents[2]/'nextion/assets/flowio-water-temperature-asset.png'
    pool_icon=Image.open(pool_icon_path).convert('RGBA')
    # Pool ladder/waves above the live value in a dedicated centre column.
    # The gauge sprites begin at x=0..190 and x=290..480: keep the entire
    # icon within 226..260 and leave y=76..101 for up to "99.9°C".
    pool_icon=pool_icon.resize((27*S,22*S),Image.Resampling.LANCZOS)
    image.alpha_composite(pool_icon,(226*S,46*S))
    d=ImageDraw.Draw(image)
    d.rounded_rectangle((251*S,51*S,255*S,63*S),radius=2*S,
                        fill=(239,250,255,255),
                        outline=(158,220,250,255),width=S)
    d.ellipse((250*S,61*S,256*S,68*S),fill=(234,247,255,255),
              outline=(147,221,248,255),width=S)
    d.line(((253*S),(54*S),(253*S),(63*S)),
           fill=(246,58,66,255),width=S)
    d.ellipse((252*S,64*S,255*S,67*S),fill=(248,57,64,255))
    # Cyan wave in front of the red bulb, as on the approved asset.
    d.arc((246*S,63*S,260*S,71*S),195,348,
          fill=(9,222,247,255),width=S)
    # Compact blue / green / blue 3D buttons with their captions INSIDE.
    # Touch object names remain b0 (configuration), b1 (alarms),
    # and m0 (switch functions); NO change to their serial actions.
    button_3d(image,(70,249,166,302),'Paramètres','gear')
    button_3d(image,(192,249,288,302),'Alarmes','bell','green')
    button_3d(image,(314,249,410,302),'Fonctions','grid')
    return image.convert('RGB')

def _shade(rgb, intensity):
    """3D illumination confined to a dial stroke, not the flat navy base."""
    return tuple(max(0,min(255,round(value*intensity))) for value in rgb)


GAUGE_W,GAUGE_H=190,190
GAUGE_LX,GAUGE_RX,GAUGE_Y=0,290,47
GAUGE_CX,GAUGE_CY=95,97

def dosing_gauge_pipe(d,kind):
    """Keep the upstream hose segment in each gauge sprite.

    Native xpic gauge redraws cover y=47..236. Drawing the segment inside
    the dial (not on the static background) prevents the coloured hose from
    disappearing whenever a live pH or ORP needle moves.
    Its lower end meets the injector sprite at absolute y=238.
    """
    assert kind in ('pH','ORP')
    if kind=='pH':
        points=((32,165),(18,165),(18,189))
        liquid=(243,185,26,255)
        rim=(254,229,125,255)
        clamp=(218,223,215,255)
        left,right=15,21
    else:
        points=((158,165),(172,165),(172,189))
        liquid=(243,73,43,255)
        rim=(255,162,100,255)
        clamp=(218,223,215,255)
        left,right=169,175
    line(d,points,(7,24,44),7)
    line(d,points,(143,161,167),5)
    line(d,points,liquid,3)
    line(d,((points[0][0],164),(points[1][0],164)),rim,1)
    d.rounded_rectangle((left*S,184*S,right*S,189*S),
                        radius=2*S,fill=clamp,
                        outline=(60,80,89,255),width=S)


def gauge_sprite(kind):
    """Large 190x190 chrome dials, red/yellow/green/yellow/red upper scale.

    The ESP32 updates the original native value components and the Nextion
    overlays the 21-position needle. No fixed measured value is drawn.
    """
    assert kind in ('pH','ORP')
    im=Image.new('RGBA',(GAUGE_W*S,GAUGE_H*S),(*NAVY,255))
    d=ImageDraw.Draw(im)
    d.ellipse((2*S,4*S,188*S,188*S),fill=(2,29,60,255),
              outline=(66,137,182,255),width=3*S)
    d.arc((4*S,5*S,186*S,187*S),187,344,
          fill=(244,251,255,255),width=4*S)
    d.arc((5*S,5*S,185*S,186*S),8,168,
          fill=(82,137,170,255),width=3*S)
    d.ellipse((11*S,12*S,179*S,181*S),fill=(4,31,66,255),
              outline=(8,180,230,255),width=2*S)
    d.ellipse((18*S,20*S,172*S,173*S),fill=(3,21,46,255),
              outline=(3,69,123,255),width=S)
    # Continuous real-value thresholds, same scale used by the 3.5in
    # firmware. pH <6.5 red, 6.5-<7.0 orange, 7.0-<7.7 green,
    # 7.7-8.0 orange, >8.0 red; ORP 600/650/750/800 mV.
    domain,bounds=((6.0,8.5),(6.5,7.0,7.7,8.0)) if kind=='pH' else (
                    (550.0,850.0),(600.0,650.0,750.0,800.0))
    zone_colors=((254,39,86),(255,154,31),(98,252,55),
                 (255,154,31),(254,39,86))
    edges=(domain[0],)+bounds+(domain[1],)
    for i,c in enumerate(zone_colors):
        first=180+180*(edges[i]-domain[0])/(domain[1]-domain[0])
        last=180+180*(edges[i+1]-domain[0])/(domain[1]-domain[0])
        # Thicker and wider zones (19/16/3 px) rather than the old narrow arc.
        d.arc((18*S,18*S,172*S,172*S),first,last,
              fill=(*tuple(round(v*.48) for v in c),255),width=19*S)
        d.arc((20*S,20*S,170*S,170*S),first,last,
              fill=(*c,255),width=16*S)
        d.arc((22*S,22*S,168*S,168*S),first,last,
              fill=(*tuple(min(255,round(v*1.17)) for v in c),255),
              width=3*S)
    # 21 graduations - never overpaint the center bearing on live redraw.
    for i in range(21):
        a=math.pi+i*math.pi/20
        xx,yy=math.cos(a),math.sin(a)
        r0=62 if i%5==0 else 68
        line(d,[(GAUGE_CX+xx*r0,GAUGE_CY+yy*r0),
                (GAUGE_CX+xx*75,GAUGE_CY+yy*75)],
             (237,251,255),2 if i%5==0 else .7)
    # Enlarged value inset aligned to an opaque Nextion text widget with
    # exactly the same navy bco, avoiding the rectangular black overlay.
    d.rounded_rectangle((44*S,137*S,146*S,180*S),radius=9*S,
                        fill=(*NAVY,255),outline=(24,186,244,255),width=2*S)
    # Place scale labels BELOW the coloured arcs, closer to the pivot.
    # There is at least 12px radial clearance between glyphs and bands.
    for value in ((6.5,7.3,8.0) if kind=='pH' else (600,700,800)):
        a=math.radians(180+180*(value-domain[0])/(domain[1]-domain[0]))
        x=GAUGE_CX+46*math.cos(a)
        y=GAUGE_CY+46*math.sin(a)
        label=f'{value:.1f}' if kind=='pH' else str(value)
        text(d,label,x,y,10)
    if kind=='pH':
        text(d,'pH',95,125,20)
    else:
        text(d,'ORP',95,125,19)
        # Unit above the value capsule, beside the dial needle.
        text(d,'mV',151,106,9)

    # A continuous coloured hose meets the animated miniature injector.
    dosing_gauge_pipe(d,kind)
    return im


def gauge_needle_points(origin_x,index):
    theta=math.pi+index*math.pi/20
    cx,cy=origin_x+GAUGE_CX,GAUGE_Y+GAUGE_CY
    return cx,cy,round(cx+62*math.cos(theta)),round(cy+62*math.sin(theta)), -math.sin(theta),math.cos(theta)


def draw_preview_gauge_cursor(image,origin_x,percent):
    idx=max(0,min(20,(int(percent)+7)//14))
    cx,cy,tx,ty,nx,ny=gauge_needle_points(origin_x,idx)
    d=ImageDraw.Draw(image)
    d.line((cx+2,cy+2,tx+2,ty+2),fill=(0,20,39),width=4)
    # Match the actual Nextion 3D red needle instead of rendering a
    # misleading blue pointer only in the Pillow demonstration PNG.
    d.line((cx-1,cy+1,tx-1,ty+1),fill=(254,54,57),width=3)
    d.line((cx+1,cy-1,tx+1,ty-1),fill=(255,120,105),width=2)
    d.line((cx,cy,tx,ty),fill=(248,253,255),width=1)
    d.ellipse((cx-7,cy-7,cx+7,cy+7),fill=(2,28,69))
    d.ellipse((cx-5,cy-5,cx+5,cy+5),fill=(202,240,251))
    d.ellipse((cx-3,cy-3,cx+3,cy+3),fill=(8,101,168))

FAN_X,FAN_Y,FAN_SIZE=205,122,70
FAN_RING_ATLAS_Y=510
FAN_CORE_SIZE=42
FAN_CORE_X=FAN_X+(FAN_SIZE-FAN_CORE_SIZE)//2
FAN_CORE_Y=FAN_Y+(FAN_SIZE-FAN_CORE_SIZE)//2
FAN_CORE_ATLAS_X=350
FAN_FRAMES=11


def _cubic(a,b,c,d,steps=12):
    return [((1-t)**3*a[0]+3*(1-t)**2*t*b[0]+3*(1-t)*t*t*c[0]+t**3*d[0],
             (1-t)**3*a[1]+3*(1-t)**2*t*b[1]+3*(1-t)*t*t*c[1]+t**3*d[1])
            for t in (i/steps for i in range(steps+1))]


def _turn(point, theta, centre=FAN_CORE_SIZE/2):
    """Rotate a blade point around the exact 21px centre."""
    u, v = point
    cs, sn = math.cos(theta), math.sin(theta)
    return ((centre + u*cs - v*sn)*S,
            (centre + u*sn + v*cs)*S)


def _blend(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(round(a[i]*(1-t)+b[i]*t) for i in range(3))


def ring_frame(bg,status):
    """Full 360-degree glossy cyan bezel; pressure adds a small accent.

    The earlier split arcs looked like a broken circle. All five PSI
    variants now use the same uninterrupted 70px circular frame.
    The opaque 42px core sits entirely inside the bezel (its corners are
    29.7px from centre, while the bezel starts at radius 31px).
    """
    assert 0 <= status <= 4
    im = bg.crop((FAN_X*S, FAN_Y*S, (FAN_X+FAN_SIZE)*S,
                  (FAN_Y+FAN_SIZE)*S)).convert("RGBA")
    shades = ((120,153,181), (96,239,79), (255,216,73),
              (255,143,54), (255,70,92))
    active = shades[status]

    # Soft outer glow, without any opaque corners in the HMI bitmap.
    glow = Image.new("RGBA", im.size, (0,0,0,0))
    gd = ImageDraw.Draw(glow)
    gd.ellipse((4*S,4*S,66*S,66*S),
               outline=(0,185,250,115), width=3*S)
    im = Image.alpha_composite(im, glow.filter(ImageFilter.GaussianBlur(2*S)))

    d = ImageDraw.Draw(im)
    # Continuous dark recessed basin. The 42px animation sprite uses the
    # same flat inner RGB value, so no central square is visible.
    d.ellipse((2*S,2*S,68*S,68*S),
              fill=(3,17,31,255), outline=(5,77,133,255),width=2*S)
    d.ellipse((3*S,3*S,67*S,67*S),
              outline=(8,207,250,255),width=3*S)
    # Upper-left specular reflection + lower-right depth create a true 3D rim.
    d.arc((4*S,4*S,66*S,66*S),194,325,
          fill=(220,250,255,255),width=2*S)
    d.arc((4*S,4*S,66*S,66*S),15,143,
          fill=(4,89,162,255),width=2*S)
    d.ellipse((7*S,7*S,63*S,63*S),
              outline=(17,114,171,255),width=S)
    # Thin status cue *inside* the full cyan circumference; no more broken
    # or detached pressure arcs.
    d.arc((9*S,9*S,61*S,61*S),224,306,
          fill=(*active,255),width=S)
    return im.convert("RGB")


def blade_frame(frame):
    """Four curved, metallic cyan 3D blades + a reflective raised hub.

    0 = muted stationary OFF, 1..10 = glossy ON rotation phases.
    These eleven pressure-independent 42px frames keep the compact
    812x578 atlas and 50ms animation, with no extra memory allocation.
    """
    assert 0 <= frame < FAN_FRAMES
    im = Image.new("RGBA", (FAN_CORE_SIZE*S,FAN_CORE_SIZE*S),
                   (3,17,31,255))
    phase = (max(0, frame-1)*math.pi/20) if frame else 0
    is_on = frame != 0

    # Curved asymmetric outline, repeated by a precise quarter-turn:
    # four identical swept blades like the approved dashboard mock-up.
    blade_curves = [
        ((1,-4),(-2,-5),(-7,-8),(-9,-12)),
        ((-9,-12),(-11,-15),(-11,-19),(-6,-19)),
        ((-6,-19),(-1,-20),(5,-18),(7,-14)),
        ((7,-14),(9,-11),(8,-7),(4,-4)),
        ((4,-4),(3,-3),(2,-3),(1,-4)),
    ]
    outline = [point for curve in blade_curves
               for point in _cubic(*curve, steps=9)]
    w, h = im.size

    for blade in range(4):
        angle = phase + blade*math.pi/2
        co, si = math.cos(angle),math.sin(angle)
        coords = [_turn(pt, angle) for pt in outline]

        # A soft offset silhouette provides thickness behind each blade.
        shadow_mask = Image.new("L", (w,h),0)
        sd = ImageDraw.Draw(shadow_mask)
        sd.polygon([(x+0.9*S,y+1.15*S) for x,y in coords],fill=185)
        shadow = Image.new("RGBA", (w,h), (0,4,22,0))
        shadow.putalpha(shadow_mask.filter(ImageFilter.GaussianBlur(1.0*S)))
        im = Image.alpha_composite(im,shadow)

        mask = Image.new("L", (w,h),0)
        ImageDraw.Draw(mask).polygon(coords,fill=255)
        # Per-pixel light across the swept surface. Blue shadow at the
        # lower edge rises to a pale cyan ridge on the opposite edge.
        # The gradient follows each rotation rather than rotating a static
        # highlight independently of the shape.
        surface = Image.new("RGB",(w,h))
        px = surface.load()
        cx = cy = FAN_CORE_SIZE/2
        for yy in range(h):
            ry = yy/S-cy
            for xx in range(w):
                rx = xx/S-cx
                local_x = rx*co+ry*si
                local_y = -rx*si+ry*co
                t = (local_x+11)/20
                if t < 0.53:
                    colour = _blend((7,68,146),(2,181,244),t/0.53)
                else:
                    colour = _blend((2,181,244),(194,252,255),
                                    (t-0.53)/0.47)
                # Tip is slightly darker than the lit curved shoulder.
                depth = 0.86 if local_y < -17 else 1.0
                if not is_on:
                    colour = _blend((24,57,79),(94,152,177),t)
                px[xx,yy] = tuple(round(v*depth) for v in colour)
        im.paste(surface,(0,0),mask)

        d = ImageDraw.Draw(im)
        d.line(coords+[coords[0]],fill=(5,113,193,255),width=max(1,S//2))
        if is_on:
            # Fine curved reflective ridge; not a thick white stick.
            shine = [(-6,-13),(-5,-16),(-3,-17),(-1,-17),(2,-15)]
            d.line([_turn(pt,angle) for pt in shine],
                   fill=(208,251,255,215),width=max(1,S//2))

    # Layered central bearing: dark drop shadow, polished steel/cyan rim,
    # recessed blue centre and a small upper-left specular glint.
    d = ImageDraw.Draw(im)
    cx = cy = FAN_CORE_SIZE/2
    d.ellipse(((cx-4+0.8)*S,(cy-4+1.1)*S,
               (cx+4+0.8)*S,(cy+4+1.1)*S),fill=(0,5,28,255))
    d.ellipse(((cx-4.1)*S,(cy-4.1)*S,
               (cx+4.1)*S,(cy+4.1)*S),
              fill=(17,156,214,255),outline=(224,251,255,255),
              width=max(1,S//2))
    d.ellipse(((cx-2.6)*S,(cy-2.6)*S,
               (cx+2.6)*S,(cy+2.6)*S),
              fill=(2,53,128,255))
    d.ellipse(((cx-1.6)*S,(cy-2.0)*S,
               (cx-0.2)*S,(cy-0.5)*S),
              fill=(236,254,255,255))
    return im.convert("RGB")


WIFI_X,WIFI_Y,WIFI_W,WIFI_H=425,1,43,38
WIFI_ATLAS_Y=580
WIFI_LEVELS=5


def wifi_frame(bg,level):
    """Live RSSI tier frames: 0=offline, 1=red, 2=amber, 3=cyan, 4=green.

    Outer arcs are additive: higher levels illuminate more segments,
    with one consistent color per newly activated arc. No simulated RSSI.
    """
    assert 0<=level<5
    image=bg.crop((WIFI_X*S,WIFI_Y*S,(WIFI_X+WIFI_W)*S,
                   (WIFI_Y+WIFI_H)*S)).convert('RGBA')
    colors=((255,80,88),(255,197,38),(9,218,250),(111,243,40))
    inactive=(64,93,119)
    d=ImageDraw.Draw(image)
    cx,cy=21.5,31
    for ring in range(1,4):
        radius=6+ring*5.7
        box=tuple(round(q*S) for q in
                  (cx-radius,cy-radius,cx+radius,cy+radius))
        color=colors[ring] if level>=ring+1 else inactive
        d.arc(box,205,335,fill=(*color,255),width=3*S)
    # The central indicator follows the *current* RSSI tier, so a strong
    # connection has a green dot (not a misleading red one).
    dot=colors[level-1] if level>=1 else inactive
    d.ellipse(((cx-3)*S,(cy-3)*S,(cx+3)*S,(cy+3)*S),fill=(*dot,255))
    if level>=1:
        image=halo(image,lambda od: od.ellipse(
            ((cx-2)*S,(cy-2)*S,(cx+2)*S,(cy+2)*S),
            fill=(*colors[level-1],95)),1)
    return image.convert('RGB')


# Red alert overlay is drawn in a separate atlas tile so HMI can switch
# from normal green to active red using globals.vaAlarms, without redrawing
# any gauges or altering their live cursor / temperature widgets.
ALARM_X,ALARM_Y,ALARM_W,ALARM_H=192,249,96,53
ALARM_NORMAL_ATLAS_X=390
ALARM_ACTIVE_ATLAS_X=510

def alarm_active_sprite():
    im=Image.new('RGBA',(ALARM_W*S,ALARM_H*S),(*NAVY,255))
    button_3d(im,(0,0,ALARM_W,ALARM_H),'Alarmes','bell','red')
    return im.resize((ALARM_W,ALARM_H),Image.Resampling.LANCZOS)

def render(source,preview):
    project=(source/'app.toml').read_text(encoding='utf-8')
    if 'screen = "NX4832K035"' not in project or 'rotation = 90' not in project:
        raise ValueError('only NX4832K035 at 90 degrees is supported')
    pictures=source/'pictures'
    assert (pictures/'picture-0003.png').is_file(), 'expected an editable RGB Home atlas'
    bg=make_background()
    atlas=Image.new('RGB',(812,DOSER_ATLAS_Y+DOSER_ATLAS_H),NAVY)
    ph=gauge_sprite('pH').resize((GAUGE_W,GAUGE_H),Image.Resampling.LANCZOS)
    orp=gauge_sprite('ORP').resize((GAUGE_W,GAUGE_H),Image.Resampling.LANCZOS)
    atlas.paste(ph,(0,0))
    atlas.paste(orp,(GAUGE_W,0))
    atlas.paste(bg.crop((ALARM_X*S,ALARM_Y*S,
                         (ALARM_X+ALARM_W)*S,(ALARM_Y+ALARM_H)*S))
                .resize((ALARM_W,ALARM_H),Image.Resampling.LANCZOS),
                (ALARM_NORMAL_ATLAS_X,0))
    atlas.paste(alarm_active_sprite(),(ALARM_ACTIVE_ATLAS_X,0))
    for state in range(5):
        ring=ring_frame(bg,state).resize((FAN_SIZE,FAN_SIZE),Image.Resampling.LANCZOS)
        atlas.paste(ring,(state*FAN_SIZE,FAN_RING_ATLAS_Y))
    for frame in range(FAN_FRAMES):
        core=blade_frame(frame).resize((FAN_CORE_SIZE,FAN_CORE_SIZE),Image.Resampling.LANCZOS)
        atlas.paste(core,(FAN_CORE_ATLAS_X+frame*FAN_CORE_SIZE,FAN_RING_ATLAS_Y))
    for level in range(WIFI_LEVELS):
        tile=wifi_frame(bg,level).resize((WIFI_W,WIFI_H),Image.Resampling.LANCZOS)
        atlas.paste(tile,(level*WIFI_W,WIFI_ATLAS_Y))
    atlas.paste(bg.resize((480,320),Image.Resampling.LANCZOS),(0,GAUGE_H))
    # Full self-erasing frames per dosing pump, with moving light in hoses.
    for kind in ('pH','ORP'):
        for phase in range(DOSER_FRAMES):
            atlas.paste(doser_frame(bg,kind,phase),
                        (atlas_x(kind,phase),DOSER_ATLAS_Y))
    atlas.save(pictures/'picture-0003.png',optimize=True)

    # Live-data demonstration, clearly not a screenshot or real sensor values.
    demo=bg.resize((480,320),Image.Resampling.LANCZOS)
    demo.paste(ph,(GAUGE_LX,GAUGE_Y))
    demo.paste(orp,(GAUGE_RX,GAUGE_Y))
    demo.paste(ring_frame(bg,1).resize((70,70),Image.Resampling.LANCZOS),
               (FAN_X,FAN_Y))
    demo.paste(blade_frame(4).resize((42,42),Image.Resampling.LANCZOS),
               (FAN_CORE_X,FAN_CORE_Y))
    demo.paste(wifi_frame(bg,4).resize((WIFI_W,WIFI_H),Image.Resampling.LANCZOS),
               (WIFI_X,WIFI_Y))
    draw_preview_gauge_cursor(demo,GAUGE_LX,round((7.42-6.0)/(8.5-6.0)*280))
    draw_preview_gauge_cursor(demo,GAUGE_RX,round((742-550)/(850-550)*280))
    d=ImageDraw.Draw(demo)
    d.text((95,203),'7.42',font=preview_font(25),fill=WHITE,anchor='mm')
    d.text((385,203),'742',font=preview_font(25),fill=WHITE,anchor='mm')
    # Stress-test the actual maximum transmitted value. The native field is
    # centred at x=194..286, y=76..101 with 24 px Nextion font.
    d.text((240,88),'99.9°C',font=preview_font(22),fill=WHITE,anchor='mm')
    d.text((115,19),'18.6°C',font=preview_font(20),fill=WHITE,anchor='lm')
    d.text((292,19),'28/11/26',font=preview_font(17),fill=WHITE,anchor='mm')
    d.text((380,19),'15:36',font=preview_font(18),fill=WHITE,anchor='mm')
    # Real atlas sprites in representative injection phases only.
    # Physical Nextion uses idle phase 0 unless actual state bits are ON.
    demo.paste(doser_frame(bg,'pH',2),(DOSER_X_LEFT,DOSER_Y))
    demo.paste(doser_frame(bg,'ORP',3),(DOSER_X_RIGHT,DOSER_Y))
    preview.parent.mkdir(parents=True,exist_ok=True)
    demo.save(preview,optimize=True)
    print('Home atlas=812x676: pH/ORP safety sectors, live motor, 2 five-frame dosing pumps')
    print('Preview SHA256',hashlib.sha256(preview.read_bytes()).hexdigest())

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source',required=True,type=Path)
    parser.add_argument('--preview',required=True,type=Path)
    options=parser.parse_args()
    render(options.source,options.preview)
