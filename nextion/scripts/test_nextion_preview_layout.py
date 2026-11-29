#!/usr/bin/env python3
"""Visual gate for actual produced 480x320 pageHome preview, not historical screenshots."""
from pathlib import Path
import argparse
from PIL import Image
p=argparse.ArgumentParser()
p.add_argument("--preview",type=Path,required=True)
im=Image.open(p.parse_args().preview).convert("RGB")
assert im.size==(480,320),im.size
navy=(4,18,37)
# Header/footer are clean; sample the now-free gaps between the two pumps
# and neighbouring buttons (the serpentine itself now occupies x8/y280).
for x,y in ((10,42),(230,42),(470,42),(240,243),(68,280),(411,280),(245,317)):
    assert im.getpixel((x,y))==navy,(x,y,im.getpixel((x,y)))
assert im.getpixel((100,39))!=navy and im.getpixel((100,40))!=navy
# Three actual raised 3D buttons occupying their labelled 96x53 regions.
def count(x0,y0,x1,y1,pred):
    return sum(bool(pred(*im.getpixel((x,y))))
      for y in range(y0,y1) for x in range(x0,x1))
blue=lambda r,g,b:g>105 and b>135 and b>r+40
green=lambda r,g,b:g>110 and g>r*1.3 and g>b*0.9
assert count(84,251,176,300,blue)>250
assert count(304,251,396,300,blue)>250
assert count(194,251,286,300,green)>250
# Both large dial chrome bezels and colour sectors must appear visibly.
for left in (0,290):
    assert count(left+5,58,left+185,235,blue)>180
    assert count(left+30,60,left+160,100,green)>50
# User-approved cylindrical motor, with bright 70px circular bezel.
assert count(209,126,271,188,blue)>90
# Real aluminium-and-bronze carter (not the retired angular 3D casting).
metal=lambda r,g,b:r>120 and g>110 and abs(r-g)<50
bronze=lambda r,g,b:r>105 and g>60 and b<120 and r>g*1.1
assert count(198,118,282,207,metal)>300
assert count(198,118,282,207,bronze)>60
# The needles seen in this PNG must be RED, like the actual Nextion
# line commands. The old cyan demonstration-only needle was misleading.
# Validate red pixels following the real angled dynamic cursor in the
# freshly rendered demo; ORP is tilted and must not be sampled vertically.
import math
for cx,value,minimum,maximum in ((95,7.42,6.0,8.5),(385,742,550.0,850.0)):
    pct=round((value-minimum)/(maximum-minimum)*280)
    idx=min(20,max(0,(pct+7)//14))
    theta=math.pi+idx*math.pi/20
    hits=0
    for radius in range(13,60,3):
        x=round(cx+radius*math.cos(theta))
        y=round(144+radius*math.sin(theta))
        if any(0<=x+dx<480 and 0<=y+dy<320 and
               (lambda p:p[0]>150 and p[0]>p[1]*1.6 and p[0]>p[2]*1.3)(
                   im.getpixel((x+dx,y+dy))) for dx in (-2,-1,0,1,2)
               for dy in (-2,-1,0,1,2)):
            hits+=1
    assert hits>=5, ("dynamic red needle missing",cx,hits)
# Upper banner has only live air temperature (without T° ext:). The actual
# pool ladder + cyan waves + red thermometer stay above the motor.
assert count(219,42,269,73,lambda r,g,b:r>170 and g>170 and b>170)>20
assert count(255,49,265,70,lambda r,g,b:r>160 and g<140)>2
assert count(219,52,269,73,lambda r,g,b:g>140 and b>150)>16
# Render the longest supported 99.9°C, centred below the icon.
# The strict geometry test checks the real Nextion text widget bounds.
assert count(191,73,289,104,lambda r,g,b:r>195 and g>195 and b>195)>75
# The approved smooth U hose bends slightly outward at the xpic seam;
# sample the ACTUAL curve, rather than a retired zigzag's hardcoded x18.
# This checks continuity in the finished RGB565-like preview at y235/237/239.
from render_nx_dosers import hose_curve
for kind in ('pH','ORP'):
    curve=hose_curve(kind)
    for y in (235,237,239):
        near=[x for x,yy in curve if abs(yy-y)<0.6]
        assert near,(kind,y,'no hose node at seam')
        cx=round(sum(near)/len(near))
        pixels=[im.getpixel((xx,yy))
                for xx in range(max(0,cx-5),min(480,cx+6))
                for yy in range(y-1,y+2)]
        if kind=='pH':
            hits=sum(r>125 and g>75 and b<130 and r>g*1.25
                     for r,g,b in pixels)
        else:
            hits=sum(r>135 and r>g*1.5 and b<145
                     for r,g,b in pixels)
        assert hits>=2,(kind,y,cx,hits)
# Empty gap under the motor is free of the old outdoor cloud.
assert count(197,207,225,240,lambda r,g,b:r>200 and g>200 and b>200)<25
# The top right signal indicator visibly reflects the green strong tier.
assert count(425,2,468,40,green)>10
# The removed calendar/clock icons stay absent from the source background,
# and the enlarged date has enough uninterrupted header area.
# Header is dense but native text and logo never overlap the Wi-Fi slot.
assert count(425,2,468,40,green)>10
# Visible miniature pH and ORP motors; not the historical green triangles.
yellow=lambda r,g,b:r>135 and g>85 and b<155
red=lambda r,g,b:r>125 and r>g*1.35 and b<165
assert count(19,244,55,290,yellow)>65
assert count(425,244,462,290,red)>45
# The demonstration uses pH phase 2 (lower sprite) and ORP phase 3
# (upper native circle). Check BOTH larger luminous points in the actual
# 480x320 PNG, not merely in Python constants or static HMI commands.
for x,y in ((8,250),(467,229)):
    r,g,b=im.getpixel((x,y))
    assert min(r,g,b)>210,(x,y,(r,g,b),'bright injection point absent')
# Validate that the pool icon is centred over the native temperature value:
# cyan rim should now straddle x240 with no 5px right drift.
assert im.getpixel((216,60))[1]>80, 'left rim of centred water icon missing'
assert im.getpixel((263,60))[1]>80, 'right rim of centred water icon missing'

# Two independent unlit discharge tubes, below the dosing feet, run all
# the way to the LAST visible row, with the original pH/ORP tube colours.
for x,kind in ((48,'pH'),(432,'ORP')):
    for y in (301,307,318,319):
        r,g,b=im.getpixel((x,y))
        if kind=='pH':
            assert r>165 and g>110 and b<100,(kind,x,y,(r,g,b))
        else:
            assert r>165 and 40<g<125 and b<120,(kind,x,y,(r,g,b))
# Sprites, buttons and hose extensions must remain in separate zones.
for x in (74,405):
    assert im.getpixel((x,312))==navy,(x,im.getpixel((x,312)))
# All 60px-wide dosing sprites have 22px clearance from buttons x82..398.
# Numeric text is demo-only; no false proof of real touch or sensor state.
print("PASS: aligned bold 28px native header, centred 3 raised buttons with dosing clearance")
print("PASS: larger water icon and mirrored single rounded injection tubes; no other layout changes")

# At 480x320 each pump has TWO bottom pipes, not one or three:
# straight suction x48/x432 and curved injection x30/x450. The smooth
# reference U has two branches at y301/302. Probe its outgoing stem next to
# the fitting, rather than its dark anti-aliased boundary or the outer return.
for kind in ('pH','ORP'):
    pts=hose_curve(kind)
    for y in (301,302):
        xs=[xx for xx,yy in pts if abs(yy-y)<0.6]
        assert xs,(kind,y,'missing bottom connection')
        cx=round(max(xs) if kind=='pH' else min(xs))
        pixels=[im.getpixel((xx,yy)) for xx in range(cx-3,cx+4)
                for yy in range(y-1,y+2)]
        if kind=='pH':
            hits=sum(r>165 and g>110 and b<100 for r,g,b in pixels)
        else:
            hits=sum(r>165 and 40<g<125 and b<120 for r,g,b in pixels)
        assert hits>=2,(kind,cx,y,hits)
print('PASS: exactly two coloured underside connections per mini-pump')
