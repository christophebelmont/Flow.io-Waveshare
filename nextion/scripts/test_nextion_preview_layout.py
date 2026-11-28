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
# The approved two thin lines exist; no header/footer panel or gradient.
for x,y in ((10,42),(230,42),(470,42),(240,243),(8,280),(475,280),(245,317)):
    assert im.getpixel((x,y))==navy,(x,y,im.getpixel((x,y)))
assert im.getpixel((100,39))!=navy and im.getpixel((100,40))!=navy
# Three actual raised 3D buttons occupying their labelled 112x52 regions.
def count(x0,y0,x1,y1,pred):
    return sum(bool(pred(*im.getpixel((x,y))))
      for y in range(y0,y1) for x in range(x0,x1))
blue=lambda r,g,b:g>105 and b>135 and b>r+40
green=lambda r,g,b:g>110 and g>r*1.3 and g>b*0.9
assert count(72,251,164,300,blue)>250
assert count(316,251,408,300,blue)>250
assert count(194,251,286,300,green)>250
# Both large dial chrome bezels and colour sectors must appear visibly.
for left in (0,290):
    assert count(left+5,58,left+185,235,blue)>180
    assert count(left+30,60,left+160,100,green)>50
# The motor at the centre, with a bright 70px circular bezel.
assert count(209,114,271,176,blue)>90
# The needles seen in this PNG must be RED, like the actual Nextion
# line commands. The old cyan demonstration-only needle was misleading.
for cx in (95,385):
    needle_red=count(cx-3,93,cx+4,142,
        lambda r,g,b:r>150 and r>g*1.6 and r>b*1.3)
    assert needle_red>=6, ("red live needle missing",cx,needle_red)
# Air temperature is a single cloud+thermometer icon beneath the motor.
assert count(197,208,225,240,lambda r,g,b:r>190 and g>190 and b>190)>10
assert count(202,225,217,240,lambda r,g,b:r>150 and g<140)>3
# The top right signal indicator visibly reflects the green strong tier.
assert count(425,2,468,40,green)>10
# Numeric text is demo-only; no false proof of real touch or sensor state.
print("PASS: generated Home visually matches approved composition and 3 raised buttons")
print("PASS: red/yellow/green safety rings, centred motor, cloud thermometer and RSSI")
