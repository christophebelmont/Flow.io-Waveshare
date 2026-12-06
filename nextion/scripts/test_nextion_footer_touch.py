#!/usr/bin/env python3
"""Square 3D visual controls and native full-button hotspots plus pump touch."""
from pathlib import Path
import re
import tomllib
ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source"
obj={c["name"]:c for c in tomllib.loads((BASE/"pages/pageHome.page.toml").read_text(encoding="utf-8"))["component"]}
source=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
art=(ROOT/"nextion/scripts/render_nx_home.py").read_text(encoding="utf-8")
targets={"b0":(82,249,96,53),"b1":(192,249,96,53),
         "m0":(302,249,96,53),"m1":(205,122,70,70)}
def evt(name):
 m=re.search(r"(?ms)^on "+re.escape(name)+r":\n(.*?)(?=^on |\Z)",source)
 assert m,name
 return m.group(1)
for name,box in targets.items():
    c=obj[name]
    assert c["type"]=="hotspot"
    assert tuple(c[k] for k in ("x","y","w","h"))==box,(name,c)
    assert 0<=box[0] and 0<=box[1] and box[0]+box[2]<=480 and box[1]+box[3]<=320
for a in targets:
 for b in targets:
    if a>=b: continue
    x,y,w,h=targets[a];u,v,z,t=targets[b]
    assert not (x<u+z and u<x+w and y<v+t and v<y+h), f"{a} overlaps {b}"
assert "page pageCfgMenu" in evt("b0.up")
assert "page pageAlarms" in evt("b1.down")
assert "page pageHomeSwtch" in evt("m0.down")
assert "printh 23 03 60 09 01" in evt("m1.down")
assert "m2" not in obj
for box,label,icon,color in (
  ("(82,249,178,302)","Paramètres","gear","blue"),
  ("(192,249,288,302)","Alarmes","bell","green"),
  ("(302,249,398,302)","Fonctions","grid","blue"),
):
    assert f"button_3d(image,{box},'{label}','{icon}'" in art
assert "button_3d(im,(0,0,ALARM_W,ALARM_H),'Alarmes','bell','red')" in art
assert "d.line((8*S,39*S,472*S,39*S)" in art
assert "d.line((8*S,40*S,472*S,40*S)" in art
assert "NAVY=(4,18,37)" in art
# Historical dosing text IDs remain outside the footer touch zones but
# are hidden; real dynamic 3D pump sprites occupy the gaps.
assert tuple(obj["tpHInject"][k] for k in ("x","y","w","h"))==(40,264,24,23)
assert tuple(obj["tChlInject"][k] for k in ("x","y","w","h"))==(416,264,24,23)
assert tuple(obj["tSWGRunning"][k] for k in ("x","y","w","h"))==(231,210,24,23)
assert obj["tpHInject"]["x"]+obj["tpHInject"]["w"]<obj["b0"]["x"]
assert obj["tChlInject"]["x"]>obj["m0"]["x"]+obj["m0"]["w"]
# Doseur sprite edges x60 and x420; outer buttons must stay 22px away.
assert obj["b0"]["x"]-(0+60)==22
assert 420-(obj["m0"]["x"]+obj["m0"]["w"])==22
# Centre button remains untouched; equal 14px gaps between buttons.
assert obj["b1"]["x"]-(obj["b0"]["x"]+obj["b0"]["w"])==14
assert obj["m0"]["x"]-(obj["b1"]["x"]+obj["b1"]["w"])==14
native=evt("bInjectUpdt.down")
assert "globals.vaStates.val>>1" in native
assert "globals.vaStates.val>>2" in native
assert "xpic 0,238,60,58,sys0,618,HomeGaugepic" in native
assert "xpic 420,238,60,58,sys0,618,HomeGaugepic" in native
assert "vis tpHInject,0" in native and "vis tChlInject,0" in native
assert "globals.vaStates.val>>14" in native and "tSWGRunning.pco=Green_Color" in native
assert "ErrorToggle==1" in native
assert "tmBlink.timer" in source and "click bInjectUpdt,1" in evt("tmBlink.timer")
print("PASS: outer 96x53 buttons shifted 12px inwards; 22px dosing clearance, unchanged actions")
print("PASS: dosing glyph IDs kept hidden; independently animated pH/ORP sprites")
