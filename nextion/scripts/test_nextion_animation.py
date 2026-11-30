#!/usr/bin/env python3
"""50ms physical-filtration-driven 3D motor, preserved touch semantics."""
from pathlib import Path
import re
import tomllib
ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/tests/NX4832K035_011/7.0.0/source"
s=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
art=(ROOT/"nextion/scripts/render_nx_home.py").read_text(encoding="utf-8")
page=tomllib.loads((BASE/"pages/pageHome.page.toml").read_text(encoding="utf-8"))
o={i["name"]:i for i in page["component"]}
def evt(name):
 m=re.search(r"(?ms)^on "+re.escape(name)+r":\n(.*?)(?=^on |\Z)",s)
 assert m,name
 return m.group(1)
tick=evt("tmAnim.timer")
assert o["tmAnim"]["tim"]==50
assert "temp1=globals.vaStates.val>>0" in tick
assert "temp1=temp1&1" in tick
assert "if(temp1==1)" in tick
assert "temp%=10" in tick and "temp+=1" in tick
assert "temp=0" in tick
assert "sys0=temp*42" in tick and "sys0+=350" in tick
assert "xpic 219,136,42,42,sys0,510,HomeGaugepic" in tick
assert "xpic 205,122,70,70,sys0,510,HomeGaugepic" in tick
assert "sys1!=vaPrvPSINid.val" in tick
assert "xpic 219,136,42,42,350,510,HomeGaugepic" in evt("pageHome.loadend")
assert "tmAnim.en=1" in evt("pageHome.loadend"), "3.5-inch timer must restart after wake"
assert (o["m1"]["x"],o["m1"]["y"],o["m1"]["w"],o["m1"]["h"])==(205,122,70,70)
assert "printh 23 03 60 09 01" in evt("m1.down")
assert "on m2.down:" not in s and "m2" not in o
assert "FAN_X,FAN_Y,FAN_SIZE=205,122,70" in art
assert "FAN_RING_ATLAS_Y=510" in art
assert "FAN_CORE_SIZE=42" in art
assert "FAN_FRAMES=11" in art and "blade_frame(frame)" in art
assert "width=max(1,round(width*S))" in art
assert "atlas=Image.new('RGB',(812,DOSER_ATLAS_Y+DOSER_ATLAS_H),NAVY)" in art
print("PASS: live filtration bit controls rotation; OFF is stationary, not optimistic")
print("PASS: 70px 3D motor hotspot, 11 phases, 50ms timer, unchanged filtration command")
