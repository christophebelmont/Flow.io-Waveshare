#!/usr/bin/env python3
"""Check common 800x480 Config/Alarms table and footer geometry.

The Nextion 5in and 7in compile from exactly the same HMI source. This test
guards the full-width six-row layout and the central pager, while preserving
every real touch event, its native command and the firmware tsw contract.
"""
from pathlib import Path
import tomllib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/pages"
FOOTER = {
    "bHome": (18, 393, 70, 70),
    "bBack": (102, 393, 70, 70),
    "bPrev": (266, 393, 70, 70),
    "nPage": (344, 403, 38, 54),
    "t0": (382, 403, 34, 54),
    "nPages": (416, 403, 38, 54),
    "bNext": (464, 393, 70, 70),
    "bValid": (712, 393, 70, 70),
}
PAGES = {
    "pageCfgMenu": {"label_width": 424, "value_x": 444, "value_width": 336,
                    "footer": {**FOOTER, "bReboot": (626, 393, 70, 70)}},
    "pageAlarms": {"label_width": 564, "value_x": 584, "value_width": 196,
                   "footer": {**FOOTER}},
}
GEOMETRY = ("x", "y", "w", "h")


def box(component):
    return tuple(component[key] for key in GEOMETRY)


def intersects(a, b):
    x, y, w, h = a
    xx, yy, ww, hh = b
    return x < xx + ww and xx < x + w and y < yy + hh and yy < y + h


def get(components, name):
    assert name in components, f"missing Nextion component {name}"
    return components[name]


for page, layout in PAGES.items():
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
    assert box(get(components, "tPath")) == (18, 2, 764, 40), page
<<<<<<< HEAD
    for btn_name in ("bHome","bBack","bPrev","bNext","bValid"):
        btn = get(components, btn_name)
        assert btn["type"] == "button" and btn["sta"] == 2
        assert btn["txt"] == "", f"{page}/{btn_name}: non-empty legacy icon overlay"
        assets = {
            "bHome":(22,23), "bBack":(24,25), "bPrev":(26,27),
            "bNext":(28,29), "bValid":(32,33),
        }
        normal, pressed = assets[btn_name]
        assert btn["pic"] == f"picture-{normal:04}"
        assert btn["pic2"] == f"picture-{pressed:04}", (
            f"{page}/{btn_name}: incorrect 70x54 native footer texture"
        )
=======
    # The approved master uses native row widgets rather than the obsolete
    # full-table picture. Each footer retains native normal/pressed pictures
    # and the corresponding font glyph.
    assert "tBckGround" not in components and "tBckGround" not in event
    for btn_name in ("bHome", "bBack", "bPrev", "bNext", "bValid"):
        btn = get(components, btn_name)
        assert btn["type"] == "button" and btn["sta"] == 2
        assert btn["font"] == "Home_Icons_40" and len(btn["txt"]) == 1
        assert {btn["pic"], btn["pic2"]} == {"picture-0002", "picture-0003"}
>>>>>>> stephdust/dev
    if page == "pageAlarms":
        for row in range(6):
            assert f"  vis tV{row},0\n" in event, "Alarm blank value visible at page load"
    # Bottom border must be complete and stay within the physical panel,
    # independent of the legacy full-screen image crops.

    for i in range(6):
        y = 50 + 56 * i
        cells = (
            (f"tL{i}", (20, y, layout["label_width"], 54)),
            (f"tV{i}", (layout["value_x"], y, layout["value_width"], 54)),
            (f"bR{i}", (704, y, 76, 54)),
        )
        for name, bounds in cells:
            assert box(get(components, name)) == bounds, (
                f"{page}: unexpected layout for {name}: {box(components[name])}")
        for j, (name, bounds) in enumerate(cells):
            for other, other_box in cells[j + 1:]:
                # The Config browse hotspot intentionally overlays the final
                # 76px of its value cell; no other overlap is permitted.
                right_action_hotspot = (page in ("pageCfgMenu", "pageAlarms")
                                        and name == f"tV{i}" and other == f"bR{i}")
                assert not intersects(bounds, other_box) or right_action_hotspot, (
                    f"{page}: {name} overlaps {other}")
        assert y + 54 <= 385, f"{page}: table collides with footer"

    footer = layout["footer"]
    for name, expected in footer.items():
        comp = get(components, name)
        assert box(comp) == expected, (
            f"{page}: {name} should be in bottom bar: {box(comp)}")
        assert expected[1] >= 393 and expected[1] + expected[3] <= 468
    for i, (name, bounds) in enumerate(footer.items()):
        for other, other_box in list(footer.items())[i+1:]:
            assert not intersects(bounds, other_box), (
                f"{page}: footer {name} overlaps {other}")
    # Central pager must be visually centered on the 800px panel.
    left = footer["nPage"][0]
    right = footer["nPages"][0] + footer["nPages"][2]
    assert abs((left + right) / 2 - 400) <= 1, (
        f"{page}: pager not centered: x={left}..{right}")
    assert footer["bPrev"][0] + footer["bPrev"][2] < left
    assert footer["bNext"][0] > right
    for name in ("bHome", "bBack", "bPrev", "bNext", "bValid"):
        assert f"on {name}." in event, f"{page}: {name} touch event deleted"
    if page == "pageCfgMenu":
        reboot = get(components, "bReboot")
        assert reboot["type"] == "button" and reboot["txt"] == "p"
        assert reboot["sta"] == 2, "Reboot must be a native image button"
        assert reboot["pic"] == "picture-0002" and reboot["pic2"] == "picture-0003"
        assert reboot.get("font") == "Home_Icons_40"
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
        assert box(get(components, "jReboot")) == (626, 470, 70, 5)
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

fw = (ROOT / "src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text(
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

print("PASS: common 5/7-inch Config and Alarms six-row tables use full 764px width")
print("PASS: footer buttons are grouped with pagination centered at 400px, Reboot isolated")
print("PASS: native footer buttons at y=393..463, within the panel, Reboot preserved")
print("PASS: native full-width tables and Home icons; no runtime xpic dependencies")
