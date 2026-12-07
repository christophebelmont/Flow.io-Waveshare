#!/usr/bin/env python3
"""Approved 480x320 Nextion 3.5" header geometry and cylindrical motor asset."""
from pathlib import Path
import hashlib
import re
import tomllib

ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source'
page=tomllib.loads((SRC/'pages/pageHome.page.toml').read_text(encoding='utf-8'))
obj={c['name']:c for c in page['component']}
art=(ROOT/'nextion/scripts/render_nx_home.py').read_text(encoding='utf-8')
asset=ROOT/'nextion/assets/flowio-approved-cylindrical-pump-carter.png'
raw=asset.read_bytes()
assert raw[:8]==b'\x89PNG\r\n\x1a\n'
assert (int.from_bytes(raw[16:20],'big'),int.from_bytes(raw[20:24],'big'))==(114,108)
assert hashlib.sha256(raw).hexdigest()=='f50639cc8a583c56319efc159b62e61145373ef0eddabbb1286c22bef14bdca3', 'approved source asset was changed'
assert 'def draw_approved_cylindrical_pump(image):' in art
assert "APPROVED_CASING_X,APPROVED_CASING_Y=183,105" in art
assert 'draw_approved_cylindrical_pump(image)' in art
assert 'def draw_colored_3d_pump_casing(image):' not in art, 'retired square chassis remains'
assert 'APPROVED_CASING_W,APPROVED_CASING_H=114,108' in art
# The signed/negative outside temperature must fit the native widget.
air=obj['tAirTemp']
assert tuple(air[k] for k in ('x','y','w','h'))==(118,5,105,29)
assert air['font']=='SegoeUI_28_B'
assert air['vscope']==1 and air.get("xcen", 1)==1 and air.get("ycen", 1)==1
assert len('-12.5°C')<=air['txt_maxl']
date=obj['tDate'];time=obj['tTime']
assert tuple(date[k] for k in ('x','y','w','h'))==(230,5,95,29)
assert tuple(time[k] for k in ('x','y','w','h'))==(336,5,72,29)
assert date.get("xcen", 1)==date.get("ycen", 1)==time.get("xcen", 1)==time.get("ycen", 1)==1
assert air['font']==date['font']==time['font']=='SegoeUI_28_B'
assert all((widget['y'],widget['h'])==(5,29) for widget in (air,date,time))
# Verify actual 28px bold Nextion glyph widths, not desktop approximations.
font_bytes=(SRC/'fonts/SegoeUI_28_B.zi').read_bytes()
assert font_bytes[:1]==bytes([4]) and font_bytes[0x10]==6
assert font_bytes[7]==28
map_start=44+font_bytes[0x11]
n_chars=int.from_bytes(font_bytes[12:16],'little')
advances={}
for k in range(n_chars):
    ptr=map_start+k*10
    glyph=int.from_bytes(font_bytes[ptr:ptr+2],'little')
    advances[chr(glyph)]=font_bytes[ptr+2]
for label,widget in (('-12.5°C',air),('28/11/26',date),('19:20',time)):
    assert all(c in advances for c in label),(label,'glyph absent')
    width=sum(advances[c] for c in label)
    assert width<=widget['w'],(label,width,widget['w'])
assert 110<air['x'] and air['x']+air['w']<date['x'] and date['x']+date['w']<time['x']
assert time['x']+time['w']<425 # live RSSI sprite unchanged
assert "image.paste(wave,(10*S," in art
assert "text(d,'flow',42,20,18" in art
assert "text(d,'.io',83,20,18" in art
assert "d.text((170,19),'22.3°C',font=preview_font(19)" in art
assert "d.text((278,19),'28/11/26'" in art
assert "d.text((372,19),'19:20'" in art
# Exact original filtration interaction is not shifted by cosmetic repaint.
m1=obj['m1']
assert tuple(m1[k] for k in ('x','y','w','h'))==(205,122,70,70)
nx=(SRC/'pages/pageHome.nx').read_text(encoding='utf-8')
assert 'xpic 205,122,70,70' in nx and 'xpic 219,136,42,42' in nx
assert 'printh 23 03 60 09 01' in nx
assert 'globals.vaStates.val>>1' in nx and 'globals.vaStates.val>>2' in nx
print('PASS: approved cylindrical carter asset is byte-exact and centred under unchanged 70x70 rotor')
print('PASS: bold 28px outdoor temp/date/time fit header; logo and Wi-Fi remain clear')
