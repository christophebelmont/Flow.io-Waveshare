#!/usr/bin/env python3
"""Check native Config/Alarms interactions and firmware contracts.

Object positions belong exclusively to the native HMI/NXWright sources.
This test does not impose a separate layout or pixel-coordinate reference.
"""
from pathlib import Path
import tomllib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/pages"
PAGES = ("pageCfgMenu", "pageAlarms")


def get(components, name):
    assert name in components, f"missing Nextion component {name}"
    return components[name]


for page in PAGES:
    source = SRC / f"{page}.page.toml"
    event = (SRC / f"{page}.nx").read_text(encoding="utf-8")
    config = tomllib.loads(source.read_text(encoding="utf-8"))
    seq = config["component"]
    names = [c["name"] for c in seq]
    assert len(names) == len(set(names)), f"{page}: duplicate component name"
    components = {c["name"]: c for c in seq}
    assert config["page"]["w"] == 800 and config["page"]["h"] == 480
    for dummy in ("bDummy1", "bDummy2", "bDummy3"):
        assert dummy not in components and dummy not in event, (
            f"{page}: obsolete overlapping dummy {dummy}")
    for name in ("bHome", "bBack", "bPrev", "bNext", "bValid"):
        assert get(components, name)["type"] == "button"
    if page == "pageAlarms":
        for row in range(6):
            assert f"  vis tV{row},0\n" in event, "Alarm blank value visible at page load"
    for name in ("bHome", "bBack", "bPrev", "bNext", "bValid"):
        assert f"on {name}." in event, f"{page}: {name} touch event deleted"
    if page == "pageCfgMenu":
        assert get(components, "bReboot")["type"] == "button"
        assert "on bHome.down:" not in event, "Home long-press must not reboot"
        assert "on bReboot.down:" in event and "on bReboot.up:" in event
        down = event.split("on bReboot.down:\n", 1)[1].split("\non ", 1)[0]
        up = event.split("on bReboot.up:\n", 1)[1].split("\non ", 1)[0]
        timer = event.split("on tmReboot.timer:\n", 1)[1].split("\non ", 1)[0]
        assert "jReboot.val=0" in down and "vis jReboot,1" in down
        assert "tmReboot.en=1" in down
        assert "tmReboot.en=0" in up and "vis jReboot,0" in up
        assert "jReboot.val+=5" in timer and "if(jReboot.val>=100)" in timer
        assert "page pageReboot" in timer
        assert get(components, "tmReboot")["tim"] == 100
        assert get(components, "tmReboot")["en"] == 0
        home = event.split("on bHome.up:\n", 1)[1].split("\non ", 1)[0]
        assert "page pageHome" in home and "tmReboot.en=1" not in home
        assert "on pageCfgMenu.unload:\n  tmReboot.en=0" in event
        # The confirmation screen is shared but not touched by this change.
        confirm = (SRC / "pageReboot.nx").read_text(encoding="utf-8")
        assert "vaCountDown.val-=1" in confirm
        assert "printh 23 03 60 10 01" in confirm
        assert "on bCancel.down:" in confirm and "page pageHomeAnim" in confirm and "page pageHome" in confirm
    if page == "pageAlarms":
        assert "bHelp" not in components and "on bHelp." not in event, (
            "pageAlarms: obsolete Help button or touch event still present")
    for button, frame in (
        ("bPrev", "printh 23 02 51 05"),
        ("bNext", "printh 23 02 51 04"),
        ("bBack", "printh 23 02 51 02"),
    ):
        native_event = event.split(f"on {button}.up:\n", 1)[1].split(
            "\non ", 1)[0]
        assert frame in native_event, (
            f"{page}: touch protocol modified for {button}")

fw = (ROOT / "shared/hmi/NextionDriverUart.inc").read_text(
    encoding="utf-8")
assert "NextionConfigPresentation::update(" in fw
assert '"tsw %s,%u"' in fw
assert '"click mDrawScroll,0"' in fw
policy = (ROOT / "shared/hmi/NextionConfigPresentation.h").read_text(encoding="utf-8")
assert 'touch("bPrev", canPrev)' in policy
assert 'touch("bNext", canNext)' in policy
# No render-at-runtime dependency for the 5/7-inch native row widgets.
assert "fullWidthBrowse800" not in fw
assert '"xpic %u,%u,%u,54,0,%u,%u"' not in fw
assert '"xpic 704,%u,76,54,%u,%u,%u"' not in fw
assert 'tL0.w=' not in fw and 'tL%u.w' not in fw
home = (SRC / "pageHome.page.toml").read_text(encoding="utf-8")
assert home.count('name = "tIconWT"') == 1
assert home.count('name = "t1"') == 1
home_parts = tomllib.loads(home)["component"]
for name, pic in (("tIconWT", "picture-0015"),("t1", "picture-0016")):
    icon = next(c for c in home_parts if c["name"] == name)
    assert icon["type"] == "picture" and icon["pic"] == pic
home_code = (SRC / "pageHome.nx").read_text(encoding="utf-8")
for obsolete in ("vis tIconWT,0","vis t1,0","xpic 506,6","xpic 647,7"):
    assert obsolete not in home_code, "disappearing runtime icon still present"

print("PASS: native Config/Alarms interactions, reboot and UART contracts")
print("PASS: native widgets and Home icons; no firmware layout overrides")
