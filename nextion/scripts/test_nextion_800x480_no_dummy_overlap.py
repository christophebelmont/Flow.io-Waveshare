#!/usr/bin/env python3
"""Check common 800x480 Config/Alarms table and footer geometry.

The Nextion 5in and 7in compile from exactly the same HMI source. This test
guards the full-width six-row layout and the central pager, while preserving
every real touch event, its native command and the firmware tsw contract.
"""
from pathlib import Path
import tomllib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "nextion/tests/NX8048P050_011/7.0.0/source/pages"
FOOTER = {
    "bHome": (18, 395, 70, 64),
    "bBack": (102, 395, 70, 64),
    "bPrev": (266, 395, 70, 64),
    "nPage": (344, 395, 38, 64),
    "t0": (382, 395, 34, 64),
    "nPages": (416, 395, 38, 64),
    "bNext": (464, 395, 70, 64),
    "bValid": (712, 395, 70, 64),
}
PAGES = {
    "pageCfgMenu": {"label_width": 424, "value_x": 444, "value_width": 260,
                    "footer": {**FOOTER, "bReboot": (550, 395, 140, 64)}},
    "pageAlarms": {"label_width": 564, "value_x": 584, "value_width": 120,
                   "footer": {**FOOTER, "bHelp": (626, 395, 70, 64)}},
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
    assert box(get(components, "tBckGround")) == (18, 47, 764, 343), page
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
                assert not intersects(bounds, other_box), (
                    f"{page}: {name} overlaps {other}")
        assert y + 54 <= 385, f"{page}: table collides with footer"

    footer = layout["footer"]
    for name, expected in footer.items():
        comp = get(components, name)
        assert box(comp) == expected, (
            f"{page}: {name} should be in bottom bar: {box(comp)}")
        assert expected[1] >= 395 and expected[1] + expected[3] <= 459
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
        assert reboot["type"] == "button" and reboot["txt"] == "REBOOT"
        assert reboot["sta"] == 1 and reboot["style"] == 1 and reboot["borderw"] == 1,\
            "Reboot must be a visibly boxed color button"
        assert reboot.get("font") == "Montserra_24_medium"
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
        assert box(get(components, "jReboot")) == (550, 461, 140, 5)
        home = event.split("on bHome.up:\n", 1)[1].split("\non ", 1)[0]
        assert "page pageHome" in home and "tmReboot.en=1" not in home
        assert "on pageCfgMenu.unload:\n  tmReboot.en=0" in event
        # The confirmation screen is shared but not touched by this change.
        confirm = (SRC / "pageReboot.nx").read_text(encoding="utf-8")
        assert "vaCountDown.val-=1" in confirm
        assert "printh 23 03 60 10 01" in confirm
        assert "on bCancel.down:\n  page pageHome" in confirm
    if page == "pageAlarms":
        assert "on bHelp.up:" in event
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
for command in ("tsw bPrev,%u", "tsw bNext,%u", "vis bPrev,1",
                "vis bNext,1"):
    assert command in fw, f"firmware lost pagination control: {command}"
assert "view.pageIndex > 0U" in fw
assert "view.pageIndex + 1U < view.pageCount" in fw
# Runtime source must extend ONLY empty 5/7-inch list rows; changing
# 3.5-inch coordinates/commands or assigning an unsupported .w is forbidden.
assert fw.count('strncmp(displayIdentity_.compatibility, "NX8048P050", 10U)') == 2
assert fw.count('strncmp(displayIdentity_.compatibility, "NX8048P070", 10U)') == 2
assert "fullWidthBrowse800" in fw
assert fw.count('"xpic %u,%u,%u,54,0,%u,%u"') == 2
assert fw.count('"xpic 704,%u,76,54,%u,%u,%u"') == 2
assert 'tL0.w=' not in fw and 'tL%u.w' not in fw

print("PASS: common 5/7-inch Config and Alarms six-row tables use full 764px width")
print("PASS: footer buttons are grouped with pagination centered at 400px, Reboot isolated")
print("PASS: footer shifted 15px upward, no clipping, 2s dedicated Reboot preserved")
print("PASS: 800x480 browse rows extended without unsupported .w or overlapping objects")
