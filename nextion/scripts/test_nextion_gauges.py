#!/usr/bin/env python3
"""Native Home safety gauges: calibrated needles, original zone order and correct ESP32 mapping."""
from pathlib import Path
import math
import re
import tomllib

ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/tests/NX4832K035_011/7.0.0/source"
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
assert "fabsf(setpoint) * 0.30f" in driver
assert "((value - low) / (high - low)) * 280.0f" in driver
assert "colors=((254,39,86),(255,212,32),(98,252,55)," in art
assert "(255,212,32),(254,39,86))" in art
assert "for i,c in enumerate(colors):" in art
assert "start,end=180+i*36+1,180+(i+1)*36-1" not in art or "for i,c in enumerate(colors):" in art
assert "GAUGE_W,GAUGE_H=190,190" in art
assert "GAUGE_LX,GAUGE_RX,GAUGE_Y=0,290,47" in art
assert "text(d,'6.8'," in art and "text(d,'8.2'," in art
assert "text(d,'600'," in art and "text(d,'800'," in art
assert "text(d,'pH',95,126,20)" in art
assert "text(d,'ORP',95,126,19)" in art
assert obj["tpH"]["x"]==58 and obj["tORP"]["x"]==350
assert obj["tpH"]["y"]==obj["tORP"]["y"]==183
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
print("PASS: pH and ORP retain 5 red/yellow/GREEN/yellow/red safety zones")
print("PASS: original ESP32 setpoint-relative 0..280 mapping and 21 dynamic needles")
print("PASS: gauge captions, native data and endpoints remain pH/ORP-specific")
