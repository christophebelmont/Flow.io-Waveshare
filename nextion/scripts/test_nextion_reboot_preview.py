#!/usr/bin/env python3
"""Check pageReboot's *actual generated* 3D assets and unchanged reboot logic."""
from pathlib import Path
import argparse
import tomllib
from PIL import Image, ImageChops

NAVY=(4,18,37)
p=argparse.ArgumentParser()
p.add_argument("--source",type=Path,required=True)
p.add_argument("--preview",type=Path,required=True)
a=p.parse_args()
page=tomllib.loads((a.source/"pages/pageReboot.page.toml").read_text(encoding="utf-8"))
c={item["name"]:item for item in page["component"]}
events=(a.source/"pages/pageReboot.nx").read_text(encoding="utf-8")
assert page["page"]["name"]=="pageReboot"
assert page["page"]["sta"]==2 and page["page"]["pic"]=="picture-0059"
# Preserve the original component identities, count state, timers and action.
assert [item["name"] for item in page["component"]]==[
    "t0","tmCountDown","vaCountDown","tmHold","bCancel","t1"]
assert c["tmCountDown"]["tim"]==1000 and c["tmCountDown"]["en"]==0
assert c["tmHold"]["tim"]==2000 and c["tmHold"]["en"]==0
assert c["vaCountDown"]["val"]==10
assert c["t0"]["type"]=="text" and c["t0"]["xcen"]==c["t0"]["ycen"]==1
assert c["t0"]["font"]=="SegoeUI_59_Keypad"
assert c["t0"]["bco"]=="#071c30"
assert c["t0"]["txt"]=="10" and c["t0"]["txt_maxl"]>=8
assert c["t1"]["txt"]=="Initialisation"
assert c["t1"]["xcen"]==c["t1"]["ycen"]==1
# sta=0 is Nextion CROP-IMAGE mode. BOTH native text widgets must
# explicitly point to the 3D panel picture; otherwise their text can vanish.
for name in ("t0", "t1"):
    assert c[name]["sta"]==0, f"{name}: must remain crop image mode"
    assert c[name]["picc"]=="picture-0059", (
        f"{name}: invisible native text without the correct crop image"
    )
button=c["bCancel"]
assert button["type"]=="button"
assert (button["x"],button["y"],button["w"],button["h"])==(148,228,184,64)
assert button["sta"]==2 and (button["pic"],button["pic2"])==(
    "picture-0060","picture-0061")
assert button["txt"]=="", "caption is baked into the actual 3D button"
assert "on bCancel.down:\n  tmCountDown.en=0\n  tmHold.en=0\n  page pageHome" in events
# Test the native life cycle, not only the PIL screenshot: refresh, 10..0,
# re-entry after Cancel, and arming the timer only after painting 10.
load=events.split("on pageReboot.loadend:\n",1)[1].split("\non tmCountDown.timer:\n",1)[0]
for step in ("tmCountDown.en=0", "tmHold.en=0", "vaCountDown.val=10",
             "covx vaCountDown.val,t0.txt,0,0", "vis t0,1", "ref t0",
             "ref t1", "tmCountDown.en=1"):
    assert step in load, f"page load must repaint/restart the countdown: {step}"
assert load.index("ref t0") < load.index("tmCountDown.en=1")
assert "on tmCountDown.timer:\n  vaCountDown.val-=1" in events
assert "covx vaCountDown.val,t0.txt,0,0\n  ref t0" in events
assert "printh 23 03 60 10 01" in events, "controller reboot command removed"
assert "tmHold.en=1" in events and "on tmHold.timer:\n  rest" in events
assert 't0.txt="Init...."' in events and "covx vaCountDown.val,t0.txt" in events
# Three appended pictures, no earlier picture IDs touched.
path=a.source/"pictures"
bg=Image.open(path/"picture-0059.png").convert("RGB")
off=Image.open(path/"picture-0060.png").convert("RGB")
on=Image.open(path/"picture-0061.png").convert("RGB")
im=Image.open(a.preview).convert("RGB")
assert im.size==bg.size==(480,320)
assert off.size==on.size==(184,64)
assert ImageChops.difference(off,on).getbbox() is not None, "button lacks pressed state"
assert im.crop((148,228,332,292)).tobytes()==off.tobytes(), (
    "preview does not reuse the native HMI button sprite")
assert im.getpixel((0,0))==NAVY
assert im.getpixel((479,319))==NAVY
# Real pixels: chrome counter border, shaded interior, blue button.
assert bg.getpixel((60,145))[2]>bg.getpixel((70,145))[2]
assert sum(1 for y in range(10,45) for x in range(15,170)
           if (lambda q:q[2]>q[0]*1.3 and q[1]>75)(off.getpixel((x,y))))>350
# Countdown region must remain clear of the 3D cancel touch target.
assert c["t0"]["y"]+c["t0"]["h"]<=c["bCancel"]["y"]-24
assert c["t1"]["y"]+c["t1"]["h"]<=c["bCancel"]["y"]-12
print("PASS: real pageReboot preview and native t0/t1 use the same background picture 0059")
print("PASS: initial 10, visible native countdown repainted every second and on re-entry")
print("PASS: unchanged 10s countdown, 2s reset hold, reboot command and Cancel->Home")
