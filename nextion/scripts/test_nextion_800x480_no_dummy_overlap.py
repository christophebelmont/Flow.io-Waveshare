#!/usr/bin/env python3
"""Check the upstream 800x480 scrollbar HMI and preserve legacy Alarm events.

The new Config page deliberately uses shared one-pixel row borders.
Its toolbar and footer positions are those of the upstream master HMI;
hardware review is still required for visual/touch stacking of these controls.
"""
from pathlib import Path
import tomllib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "nextion/tests/NX8048P050_011/7.0.0/source/pages"

def load(page):
    doc = tomllib.loads((SRC / f"{page}.page.toml").read_text(encoding="utf-8"))
    seq = doc["component"]
    assert doc["page"]["w"] == 800 and doc["page"]["h"] == 480
    names = [c["name"] for c in seq]
    assert len(names) == len(set(names))
    code = (SRC / f"{page}.nx").read_text(encoding="utf-8")
    for dummy in ("bDummy1", "bDummy2", "bDummy3"):
        assert dummy not in names and dummy not in code
    return {c["name"]: c for c in seq}, code

def box(c):
    return tuple(c[k] for k in ("x", "y", "w", "h"))

def event(code, name):
    return code.split(f"on {name}:\n", 1)[1].split("\non ", 1)[0]

config, cfg = load("pageCfgMenu")
alarms, alarm = load("pageAlarms")
assert box(config["tPath"]) == (82, 13, 692, 40)
assert box(config["bHome"]) == (10, 10, 70, 57)
assert box(config["pTrack"]) == (741, 129, 35, 248)
assert config["pTrack"]["type"] == "picture"
assert config["mDrawScroll"]["type"] == "hotspot"
assert box(config["bPrev"]) == (720, 77, 80, 49)
assert box(config["bNext"]) == (719, 378, 80, 53)
for i in range(6):
    y = 90 + 55 * i
    assert box(config[f"tL{i}"]) == (20, y, 401, 56)
    assert box(config[f"tV{i}"]) == (420, y, 300, 56)
    assert f"bR{i}" not in config and f"on bR{i}." not in cfg
    assert f"printh 23 02 52 {i:02X}" in event(cfg, f"tL{i}.down")
    assert f"on tV{i}.down:" in cfg
    y = 50 + 56 * i
    assert box(alarms[f"tL{i}"]) == (20, y, 564, 54)
    assert box(alarms[f"tV{i}"]) == (584, y, 196, 54)
    assert box(alarms[f"bR{i}"]) == (704, y, 76, 54)
    assert f"printh 23 02 52 {i:02X}" in event(alarm, f"bR{i}.up")
    assert f"vis tV{i},0" in event(alarm, "pageAlarms.load")
assert "mDrawScroll" not in alarms and "pTrack" not in alarms
scroll = event(cfg, "mDrawScroll.up")
for command in ("if(nPages.val>1)", "vis bPrev,1", "vis bNext,1",
                "vis bPrev,0", "vis bNext,0", "vaTmp.val=nPages.val-1",
                "vaY.val=vaY.val/vaTmp.val", "pic 741,129,pTrack.pic"):
    assert command in scroll
for code in (cfg, alarm):
    for name, frame in (("bPrev.up", "printh 23 02 51 05"),
                        ("bNext.up", "printh 23 02 51 04"),
                        ("bBack.up", "printh 23 02 51 02"),
                        ("bValid.down", "printh 23 02 51 03")):
        assert frame in event(code, name)
assert "on bHome.down:" not in cfg
assert "page pageHome" in event(cfg, "bHome.up")
assert "tmReboot.en=1" in event(cfg, "bReboot.down")
assert "tmReboot.en=0" in event(cfg, "bReboot.up")
assert "page pageReboot" in event(cfg, "tmReboot.timer")
assert config["tmReboot"]["tim"] == 100
assert config["tmReboot"]["en"] == 0
assert "bHelp" not in alarms and "on bHelp." not in alarm
confirm = (SRC / "pageReboot.nx").read_text(encoding="utf-8")
assert "vaCountDown.val-=1" in confirm
assert "printh 23 03 60 10 01" in confirm
assert "on bCancel.down:\n  page pageHome" in confirm
home, home_code = load("pageHome")
for name, pic in (("tIconWT", "picture-0013"), ("t1", "picture-0014")):
    assert home[name]["type"] == "picture" and home[name]["pic"] == pic
for obsolete in ("vis tIconWT,0", "vis t1,0"):
    assert obsolete not in home_code
for relative in ("src/Modules/HMIModule/Drivers/NextionDriver.cpp",
                 "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp"):
    fw = (ROOT / relative).read_text(encoding="utf-8")
    assert 'readNumber_("pTrack.pic", pictureId, cfg_.displayVersionReadTimeoutMs)' in fw
    assert 'isConfigPage() && !isAlarmPage() && !sleeping_' in fw
    assert 'NextionScrollMenuCapability::isCandidate' in fw
    assert 'click mDrawScroll,0' in fw
    for cmd in ("tsw bPrev,%u", "tsw bNext,%u", "tsw bBack,%u", "tsw bValid,%u"):
        assert cmd in fw
print("PASS: new 800x480 Config scrollbar, no legacy row buttons, Alarm row protocol preserved")
print("PASS: navigation and Reboot events preserved; scrollbar is capability-gated")
