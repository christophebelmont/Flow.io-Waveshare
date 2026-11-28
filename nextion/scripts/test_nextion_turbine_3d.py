#!/usr/bin/env python3
"""Validate actual generated 812x618 Home atlas: safety dial palettes and pump animation."""
from pathlib import Path
import argparse,hashlib,math
from PIL import Image
ROOT=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser()
p.add_argument("--atlas",type=Path,default=ROOT/"nextion/tests/NX4832K035_011/7.0.0/source/pictures/picture-0003.png")
atlas=Image.open(p.parse_args().atlas).convert("RGB")
assert atlas.size==(812,676),atlas.size
ph=atlas.crop((0,0,190,190))
orp=atlas.crop((190,0,380,190))
assert ph.tobytes()!=orp.tobytes(),"pH/ORP legends lost"
# For both dials, inspect every of five distinct angular sectors. Sample
# the *actual* gauge pixels, never only renderer source strings.
# Probe the true sector midpoints (angular widths depend on thresholds),
# not five equal geometric slices as in the rejected original preview.
for name,im,minimum,maximum,mids in (
    ("pH",ph,6.0,8.5,(6.25,6.75,7.35,7.85,8.25)),
    ("ORP",orp,550.0,850.0,(575,625,700,775,825)),
):
    for i,(expected,value) in enumerate(zip(("red","orange","green","orange","red"),mids)):
        patches=[]
        angle=180+180*(value-minimum)/(maximum-minimum)
        for delta in (-5,-2,0,2,5):
            a=math.radians(angle+delta)
            for radius in range(63,80):
                x=round(95+radius*math.cos(a))
                y=round(95+radius*math.sin(a))
                if 0<=x<190 and 0<=y<190:
                    patches.append(im.getpixel((x,y)))
        assert patches,(name,i)
        if expected=="red":
            hits=sum(r>150 and r>g*1.6 and r>b*1.4 for r,g,b in patches)
        elif expected=="orange":
            hits=sum(r>160 and 70<g<210 and b<150 for r,g,b in patches)
        else:
            hits=sum(g>155 and g>r*1.35 and g>b*0.88 for r,g,b in patches)
        assert hits>=8,(name,value,expected,hits)
normal=atlas.crop((390,0,486,53))
active=atlas.crop((510,0,606,53))
assert normal.tobytes()!=active.tobytes()
for im,kind in ((normal,"green"),(active,"red")):
    px=[im.getpixel((x,y)) for x in range(96) for y in range(53)]
    if kind=="green": assert sum(g>140 and g>r*1.3 for r,g,b in px)>1000
    else: assert sum(r>150 and r>g*1.3 for r,g,b in px)>1000
rings=[atlas.crop((70*i,510,70*(i+1),580)) for i in range(5)]
assert len({hashlib.sha256(i.tobytes()).hexdigest() for i in rings})==5
cores=[atlas.crop((350+42*i,510,392+42*i,552)) for i in range(11)]
assert len({hashlib.sha256(i.tobytes()).hexdigest() for i in cores})==11
for i in cores:
    assert i.getpixel((0,0))==(3,17,31)
    px=[i.getpixel((x,y)) for x in range(42) for y in range(42)]
    assert sum(g>120 and b>g for r,g,b in px)>60
for level in range(5):
    icon=atlas.crop((level*43,580,(level+1)*43,618))
    assert icon.size==(43,38)
print("PASS: real pH/ORP threshold-weighted broad arcs red-orange-GREEN-orange-red")
print("PASS: green/red alarm tile, 5 PSI bezels, 11 distinct 3D motor phases")

# 10 independent dosing sprites use atlas rows appended after Wi-Fi.
for left in (0,300):
    dosers=[atlas.crop((left+i*60,618,left+(i+1)*60,676)) for i in range(5)]
    assert len({hashlib.sha256(im.tobytes()).hexdigest() for im in dosers})==5
# Verify the chased highlight really moves through all four distinct
# zigzag segments, rather than only changing motor rotors or a hidden pixel.
# The pale high-contrast core is designed to survive RGB565 quantization.
zigzag=[(12.5,2.5),(13,7.5),(13,12.5),(14,18)]
for left in (0,300):
    frames=[atlas.crop((left+i*60,618,left+(i+1)*60,676)) for i in range(5)]
    for phase,(x,y) in enumerate(zigzag,1):
        cx=round(60-x) if left==300 else round(x)
        cy=round(y)
        frame=frames[phase]
        samples=[frame.getpixel((xx,yy))
                 for yy in range(max(0,cy-3),min(58,cy+4))
                 for xx in range(max(0,cx-3),min(60,cx+4))]
        bright=sum(r>225 and g>216 and b>175 for r,g,b in samples)
        assert bright>=2,(left,phase,bright)
        # Compare with idle, which must not display a white chasing bolus.
        idle=[frames[0].getpixel((xx,yy))
              for yy in range(max(0,cy-3),min(58,cy+4))
              for xx in range(max(0,cx-3),min(60,cx+4))]
        idle_bright=sum(r>225 and g>216 and b>175 for r,g,b in idle)
        assert bright>idle_bright,(left,phase,bright,idle_bright)
print("PASS: both zigzag hoses carry a clearly visible 4-phase illuminated pulse")
print("PASS: static/active injection pumps and 4 rotor/pulse phases per side")
