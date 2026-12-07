#!/usr/bin/env python3
"""Native Home safety gauges: calibrated needles, original zone order and correct ESP32 mapping."""
from pathlib import Path
import math
import re
import tomllib

ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source"
art=(ROOT/"nextion/scripts/render_nx_home.py").read_text(encoding="utf-8")
script=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
page=tomllib.loads((BASE/"pages/pageHome.page.toml").read_text(encoding="utf-8"))
obj={x["name"]:x for x in page["component"]}
driver=(ROOT/"src/Modules/HMIModule/HMIModule.cpp").read_text(encoding="utf-8")

def event(name):
    m=re.search(r"(?ms)^on "+re.escape(name)+r":\n(.*?)(?=^on |\Z)",script)
    assert m, name
    return m.group(1)

assert "gaugePercentFromSetpoint_(rawValue, setpoint)" in driver
assert 'strcmp(driver_->displayVersion(), "7.0.0") == 0' in driver
assert "gaugePercentForNextion35V7_(rawValue, field)" in driver
assert "6.0f : 550.0f" in driver and "8.5f : 850.0f" in driver
assert "fabsf(setpoint) * 0.30f" in driver
assert "((value - low) / (high - low)) * 280.0f" in driver
assert "zone_colors=((254,39,86),(255,154,31),(98,252,55)," in art
assert "(255,154,31),(254,39,86))" in art
assert "for i,c in enumerate(zone_colors):" in art
assert "edges=(domain[0],)+bounds+(domain[1],)" in art
assert "fill=(*c,255),width=16*S" in art
assert "6.5,7.0,7.7,8.0" in art
assert "600.0,650.0,750.0,800.0" in art
assert "GAUGE_W,GAUGE_H=190,190" in art
assert "GAUGE_LX,GAUGE_RX,GAUGE_Y=0,290,47" in art
assert "for value in ((6.5,7.3,8.0) if kind=='pH' else (600,700,800)):" in art
assert "x=GAUGE_CX+46*math.cos(a)" in art and "y=GAUGE_CY+46*math.sin(a)" in art
assert "text(d,'pH',95,125,20)" in art
assert "text(d,'ORP',95,125,19)" in art
assert obj["tpH"]["x"]==50 and obj["tORP"]["x"]==344
assert obj["tORP"]["w"]==82 and obj["tORP"].get("xcen", 1)==1, "center the live ORP value in its capsule"
assert "text(d,\'mV\',151,106,9)" in art and "text(d,\'mV\',136,166,9)" not in art
assert "d.text((385,203),\'742\'" in art, "demo must match native ORP centering"
assert obj["tpH"]["y"]==obj["tORP"]["y"]==187
assert obj["tpH"]["font"]==obj["tORP"]["font"]=="SegoeUI_28_B"
body=event("bUpdateGauge.down")
for field,prev,objname,x,srcx,cx in (
    ("vapHPercent","vaPrvpHPercen","tpH",0,0,95),
    ("vaOrpPercent","vaPrvOrpPercen","tORP",290,190,385),
):
    assert f"xpic {x},47,190,190,{srcx},0,HomeGaugepic" in body
    start=body.index(f"if({field}.val!={prev}.val)")
    chunk=body[start:body.index("\n  }",start)+4]
    assert f"sys2={field}.val" in chunk
    assert "sys2+=7" in chunk and "sys2=sys2/14" in chunk
    blocks=re.findall(r"(?m)^\s+if\(sys2==(\d+)\)\s*\{\s*((?:\s+line [^\n]+\n){4})\s*\}",chunk)
    assert [int(i) for i,_ in blocks]==list(range(21)), (field,[int(i) for i,_ in blocks])
    for i,commands in blocks:
        i=int(i)
        tx=round(cx+62*math.cos(math.pi+i*math.pi/20))
        ty=round(144+62*math.sin(math.pi+i*math.pi/20))
        assert f"line {cx},144,{tx},{ty},65535" in commands, (field,i)
        assert [int(q.split(",")[-1]) for q in commands.strip().splitlines()]==[841,63488,64616,65535]
    assert f"cirs {cx},144,5,2047" in chunk
print("PASS: pH 6.5/7.0/7.7/8.0 and ORP 600/650/750/800 safety bands align with needles")
print("PASS: V7 3.5in absolute physical scale, V2/V6 legacy setpoint-relative scale, 21 needles")
print("PASS: gauge captions, native data and endpoints remain pH/ORP-specific")
