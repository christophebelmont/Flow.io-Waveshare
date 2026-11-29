#!/usr/bin/env python3
"""Gate real 480x320 pageHomeSwtch image against approved 8+Home contract.

Uses the *actual* HMI source PNGs, not an independent concept rendering.
Retains all 8 state-bit mappings, events and native touch component IDs.
"""
import argparse
from pathlib import Path
import tomllib
from PIL import Image, ImageChops

p=argparse.ArgumentParser()
p.add_argument("--source",type=Path,required=True)
p.add_argument("--preview",type=Path,required=True)
a=p.parse_args()
source=a.source
page=tomllib.loads((source/"pages/pageHomeSwtch.page.toml").read_text(encoding="utf-8"))
c={item["name"]:item for item in page["component"]}
events=(source/"pages/pageHomeSwtch.nx").read_text(encoding="utf-8")
img=Image.open(a.preview).convert("RGB")
bg=Image.open(source/"pictures/picture-0063.png").convert("RGB")
assert img.size==bg.size==(480,320)
assert page["page"]["name"]=="pageHomeSwtch"
assert page["page"]["sta"]==2 and page["page"]["pic"]=="picture-0063"
assert page["page"]["bco"]=="#041225"
assert img.getpixel((0,319))==(4,18,37) or img.getpixel((0,319))[2] > 28
# Eight distinct native dual-state pictures, full-card touch, 2 rows x 4.
items=(
    ("btAuto",12,61,24), ("btAutoORP",128,61,26),
    ("btAutoPH",244,61,28), ("btPHPump",360,61,30),
    ("btWinter",12,157,34), ("btLight",128,157,36),
    ("btRobot",244,157,38), ("btCHLPump",360,157,32)
)
on={"btAuto","btAutoPH","btLight"}
for name,x,y,id_ in items:
    obj=c[name]
    assert obj["type"]=="dual-state-button" and obj["sta"]==2
    assert (obj["x"],obj["y"],obj["w"],obj["h"])==(x,y,112,92)
    assert obj["pic"]==f"picture-{id_:04d}"
    assert obj["pic2"]==f"picture-{id_+1:04d}"
    off=Image.open(source/"pictures"/(obj["pic"]+".png")).convert("RGB")
    active=Image.open(source/"pictures"/(obj["pic2"]+".png")).convert("RGB")
    assert off.size==active.size==(112,92)
    assert ImageChops.difference(off,active).getbbox() is not None, f"{name} states identical"
    # ON states use green frame and inactive states bright blue frame.
    normal=off.getpixel((1,45));selected=active.getpixel((1,45))
    assert normal[2] > normal[1]*.70, (name,normal)
    assert selected[1] > selected[0]*1.3, (name,selected)
    chosen=active if name in on else off
    assert img.crop((x,y,x+112,y+92)).tobytes()==chosen.tobytes(),name
    assert f"on {name}.down:" in events,name
    assert f"vis t{('btAuto','btAutoORP','btAutoPH','btPHPump','btCHLPump','btRobot','btLight','btWinter').index(name)},0" in events
# Preserve the exact existing 8 UART command payloads.
commands={
    "btAuto":"0A", "btAutoORP":"0B","btAutoPH":"0C",
    "btPHPump":"07","btCHLPump":"08","btWinter":"0D",
    "btLight":"0E","btRobot":"0F"
}
for name,opcode in commands.items():
    assert f"on {name}.down:\n  printh 23 03 60 {opcode} 01" in events
assert events.count("printh 23 03 60 ")==8, "one of 8 commands changed"
# Exactly one visible footer control (Home); no Settings/Alarm/Functions.
home=c["pHomeIcon"];touch=c["bHome"]
assert home["type"]=="picture" and home["pic"]=="picture-0040"
assert (home["x"],home["y"],home["w"],home["h"])==(176,270,128,43)
assert (touch["x"],touch["y"],touch["w"],touch["h"])==(176,270,128,43)
assert (touch["type"])=="hotspot"
homepic=Image.open(source/"pictures/picture-0040.png").convert("RGB")
assert homepic.size==(128,43)
assert img.crop((176,270,304,313)).tobytes()==homepic.tobytes()
for source_event in ("on bHome.down:","on pHomeIcon.down:","on tHomeCaption.down:"):
    assert source_event in events
assert events.count("  page pageHome\n")==3
assert "vis tHomeCaption,0" in events and "vis tErrMessage,0" in events
# Footer blank everywhere except Home and narrow cyan separator.
for x,y in ((35,284),(142,285),(335,285),(454,285)):
    assert img.getpixel((x,y))==bg.getpixel((x,y))
# RTC lives in native text, not the picture; polling 60s independent of states.
for name in ("tDate","tTime"):
    assert c[name]["type"]=="text" and c[name]["font"]=="SegoeUI_16"
    assert c[name]["txt"].startswith("_")
assert c["tmClock"]["tim"]==60000 and c["tmUpdateBt"]["tim"]==200
assert "on bClockUpdate.down:" in events
for fragment in ("covx rtc3","covx rtc4","covx rtc2","covx rtc1","rtc0%100"):
    assert fragment in events
assert "globals.vaStates.val/65536" in events, "RSSI missing"
assert "if(sys2!=vaPrevWifi.val)" in events, "RSSI should not flicker"
# State values MUST continue updating from the ESP32 bits, not local toggles.
for divisor in (2,4,8,16,32,64,512,1024):
    assert f"sys1=sys1/{divisor}\n" in events
for name in commands:
    assert f"if({name}.val!=sys1)" in events and f"{name}.val=sys1" in events
print("PASS: native pageHomeSwtch 480x320 uses 8 genuine 3D ON/OFF sprites")
print("PASS: one centered Home footer, no ghost Config/Alarms/Functions")
print("PASS: live RTC/WiFi and all eight UART/UDP state-bit commands retained")
