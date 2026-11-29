#!/usr/bin/env python3
"""Regression test for the *real* pageAlarms 480x320 3D preview.

The 3D row style matches pageCfgMenu; the footer ONLY uses Home/Prev/Next.
Alarm severity colours,
status glyphs and row acknowledgement events remain driven by ESP32.
"""
from pathlib import Path
import argparse
import tomllib
from PIL import Image,ImageChops

p=argparse.ArgumentParser()
p.add_argument("--source",type=Path,required=True)
p.add_argument("--preview",type=Path,required=True)
a=p.parse_args()
source=a.source
alarm=tomllib.loads((source/"pages/pageAlarms.page.toml").read_text(encoding="utf-8"))
config=tomllib.loads((source/"pages/pageCfgMenu.page.toml").read_text(encoding="utf-8"))
c={x["name"]:x for x in alarm["component"]}
cfg={x["name"]:x for x in config["component"]}
events=(source/"pages/pageAlarms.nx").read_text(encoding="utf-8")
img=Image.open(a.preview).convert("RGB")
base=Image.open(source/"pictures/picture-0062.png").convert("RGB")
assert img.size==base.size==(480,320)
assert alarm["page"]["name"]=="pageAlarms"
assert alarm["page"]["bco"]=="#041225" and alarm["page"]["pic"]=="picture-0062"
assert alarm["page"]["sta"]==2
assert c["tPath"]["font"]=="Segoe24_MenuItems"
assert c["tPath"]["picc"]=="picture-0062"
# All six 3D rows are the same continuous 470px panels as Config.
for i in range(6):
    label=c[f"tL{i}"]; value=c[f"tV{i}"]; touch=c[f"bR{i}"]
    assert (label["x"],label["y"],label["w"],label["h"])==(15,39+38*i,452,30)
    assert label["type"]=="text" and label["sta"]==0
    assert label["font"]=="Segoe24_MenuItems" and label["txt"]==""
    assert (value["x"],value["y"],value["w"],value["h"])==(234,39+38*i,185,30)
    assert value["type"]=="dual-state-button" and value["sta"]==0
    assert value["font"]=="Home_Icons_32", "keep alarm-specific glyph f/o"
    assert value["xcen"]==1 and value["ycen"]==1
    assert (touch["x"],touch["y"],touch["w"],touch["h"])==(5,37+38*i,470,34)
    assert touch["type"]=="hotspot" and not any(k in touch for k in ("pic","pic2","txt"))
    assert f"on tL{i}.down:" in events
    assert f"on bR{i}.up:" in events
    assert f"on tV{i}.down:" in events
    assert events.count(f"printh 23 02 52 0{i}")==3, "row action duplicated or lost"
    assert c[f"vaEditType{i}"]["type"]=="variable"
    # The sample preview shows firmware RGB565 critical / acknowledge / neutral colours.
    status=(53925,64520,12710)[i%3]
    exp=(((status>>11)&31)*255//31,((status>>5)&63)*255//63,(status&31)*255//31)
    actual=img.getpixel((440,50+38*i))
    assert actual==exp,(i,actual,exp)
# Share the EXACT six source pictures and native touch rectangles from Config.
assert not any(k in c for k in ("bBack","bValid","bReboot","tmReboot","vaRebtCounter"))
for name in ("bHome","bPrev","bNext"):
    obj=c[name]; ref=cfg[name]
    if name=="bHome":
        assert (obj["x"],obj["y"],obj["w"],obj["h"])==(
            ref["x"],ref["y"],ref["w"],ref["h"])
    else:
        assert (obj["x"],obj["y"],obj["w"],obj["h"])==(
            {"bPrev":159,"bNext":271}[name],268,50,52
        )
    assert obj["type"]=="button" and obj["sta"]==2
    assert (obj["pic"],obj["pic2"])==(ref["pic"],ref["pic2"])
    sprite=Image.open(source/"pictures"/(obj["pic"]+".png")).convert("RGB")
    assert img.crop((obj["x"],obj["y"],obj["x"]+obj["w"],obj["y"]+obj["h"])).tobytes()==sprite.tobytes(),name
# Unused Config controls must not remain as muted background ghosts.
for x,y in ((80,286),(350,286),(420,286),(210,300)):
    assert img.getpixel((x,y))==(4,18,37), (x,y,img.getpixel((x,y)))
# 162-pixel group is exactly centred on the 480-pixel Nextion, not x=201.
assert (c["bPrev"]["x"] + c["bNext"]["x"] + c["bNext"]["w"]) / 2 == 240
assert c["bPrev"]["x"]+c["bPrev"]["w"]<=212
assert 268<=c["bNext"]["x"]
assert base.getpixel((250,300)) != (4,18,37), "centred pager capsule lost"
for name,expectedX in (("nPage",217),("t0",234),("nPages",246)):
    assert c[name]["x"]==expectedX, f"{name} must move with the pager"
    assert all(c[name][key]==cfg[name][key] for key in ("y","w","h","font"))
    assert c[name]["picc"]=="picture-0062"
# All pager text widgets together span [217,264], centred at x=240.5.
assert c["nPage"]["x"]+c["nPage"]["w"]==c["t0"]["x"]
assert c["t0"]["x"]+c["t0"]["w"]==c["nPages"]["x"]
assert c["vaCfgEdit"]["type"]=="variable" and c["vaCtxRef"]["type"]=="variable"
assert "on bHome.down:\n  // Alarm list Home: direct return, no reboot or intermediate menu.\n  page pageHome" in events
assert "on bHome.up:" not in events
assert "on bPrev.up:\n  printh 23 02 51 05" in events
assert "on bNext.up:\n  printh 23 02 51 04" in events
assert not any("on "+key+"." in events for key in ("bBack","bValid","bReboot","tmReboot"))
assert "on pageAlarms.unload:\n  printh 23 02 51 06" in events
driver=(Path(__file__).resolve().parents[2]/"src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text(encoding="utf-8")
assert "const bool fullRowMenu = versionDetected_" in driver
assert "showRowButton = fullRowMenu ? (alarmLatchOk && row.editable) : alarmLatchOk;" in driver
assert 'if (!isAlarmPage()) {' in driver
for key in ("53925U","64520U","12710U"):
    assert key in driver
print("PASS: Alarm page keeps six Config-style 3D rows, only Home/Prev/Next")
print("PASS: alarm RGB565 severity colours, six acknowledgements, Home and pagination")
print("PASS: no Back/Valid/Reboot buttons, timers, or ghost images; firmware skips missing controls")
