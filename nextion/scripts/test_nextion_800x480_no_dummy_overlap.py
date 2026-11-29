#!/usr/bin/env python3
"""Regression gate: remove redundant 800x480 navigation dummies, not real controls.

The historic 5/7-inch HMI had three painted dummy buttons on each of two
screens. They overlap real Prev/Next/Back buttons, causing Nextion Editor
component-overlap warnings. Runtime pagination already disables invalid real
buttons via tsw, so the dummies are not needed.
"""
from pathlib import Path
import tomllib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "nextion/tests/NX8048P050_011/7.0.0/source/pages"
EXPECTED = {
    "pageCfgMenu": {"bPrev": (281,401,70,75), "bNext": (446,401,70,75),
                    "bBack": (16,241,70,75)},
    "pageAlarms": {"bPrev": (281,401,70,75), "bNext": (446,401,70,75),
                   "bBack": (18,253,70,75)},
}


def intersects(a, b):
    x,y,w,h=a
    xx,yy,ww,hh=b
    return x < xx+ww and xx < x+w and y < yy+hh and yy < y+h


for page, expected in EXPECTED.items():
    page_file = SRC / f"{page}.page.toml"
    event_file = SRC / f"{page}.nx"
    config = tomllib.loads(page_file.read_text(encoding="utf-8"))
    event = event_file.read_text(encoding="utf-8")
    components = config["component"]
    names = [c["name"] for c in components]
    assert len(names) == len(set(names)), f"{page}: repeated component name"
    for dummy in ("bDummy1", "bDummy2", "bDummy3"):
        assert dummy not in names, f"{page}: obsolete overlapping {dummy}"
        assert dummy not in event, f"{page}: stale touch/vis command for {dummy}"
    actual = {}
    for button, bounds in expected.items():
        comp = next((c for c in components if c["name"] == button), None)
        assert comp and comp["type"] == "button", f"{page}: missing {button}"
        loc = tuple(comp[key] for key in ("x", "y", "w", "h"))
        assert loc == bounds, f"{page}: {button} moved: {loc} != {bounds}"
        actual[button] = loc
        assert f"on {button}.up:" in event, f"{page}: lost {button} touch event"
    for i, button in enumerate(actual):
        for other in list(actual)[i+1:]:
            assert not intersects(actual[button], actual[other]), (
                f"{page}: {button} and {other} overlap"
            )
    for button, command in (("bPrev", "printh 23 02 51 05"),
                            ("bNext", "printh 23 02 51 04"),
                            ("bBack", "printh 23 02 51 02")):
        assert command in event.split(f"on {button}.up:\n",1)[1].split(
            "\non ",1)[0], f"{page}: touch protocol changed for {button}"

fw = (ROOT / "src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text(
    encoding="utf-8")
for command in ("tsw bPrev,%u", "tsw bNext,%u", "vis bPrev,1",
                "vis bNext,1"):
    assert command in fw, f"Firmware no longer controls pagination: {command}"
assert "view.pageIndex > 0U" in fw
assert "view.pageIndex + 1U < view.pageCount" in fw

print("PASS: 6 obsolete dummy buttons absent on shared 5/7-inch HMI")
print("PASS: real Prev/Next/Back bounds and original touch frames unchanged")
print("PASS: firmware still disables impossible navigation taps with tsw")
