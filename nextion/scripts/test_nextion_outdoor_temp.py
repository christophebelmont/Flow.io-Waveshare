#!/usr/bin/env python3
"""Live outdoor/water temperatures and the integrated pool icon."""
from pathlib import Path
import tomllib
ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source"
page=tomllib.loads((BASE/"pages/pageHome.page.toml").read_text(encoding="utf-8"))
globals=tomllib.loads((BASE/"pages/globals.page.toml").read_text(encoding="utf-8"))
obj={c["name"]:c for c in page["component"]}
assert [c["name"] for c in page["component"][-2:]]==["tAirTemp","vaDoseFrame"],"append-only dosing variable preserves previous IDs"
assert "vaAirTemp" in {c["name"] for c in globals["component"]}
assert "vaWaterTemp" in {c["name"] for c in globals["component"]}
assert obj["tAirTemp"]["vscope"]==obj["tWaterTemp"]["vscope"]==1
# Live temperature components keep their old IDs and global data source.
assert (obj["tAirTemp"]["x"],obj["tAirTemp"]["y"],obj["tAirTemp"]["w"])==(118,5,105)
assert obj["tAirTemp"]["font"]=="SegoeUI_28_B"
assert obj["tDate"]["font"]==obj["tTime"]["font"]==obj["tAirTemp"]["font"]
assert all((obj[n]["y"],obj[n]["h"])==(5,29) for n in ("tAirTemp","tDate","tTime"))
assert tuple(obj["tWaterTemp"][k] for k in ("x","y","w","h"))==(190,73,100,31)
assert obj["tWaterTemp"]["font"]=="SegoeUI_28_B"
assert obj["tWaterTemp"].get("xcen", 1)==obj["tWaterTemp"].get("ycen", 1)==1
# Both pH and ORP sprite footprints reach the full 47..237 height.
# Prove that the maximum "99.9°C" will not enter either gauge or motor.
water=obj["tWaterTemp"]
assert 190<=water["x"] and water["x"]+water["w"]<=290
assert water["y"]>=72 and water["y"]+water["h"]<=104
assert len("99.9°C")<=water["txt_maxl"]
assert water["x"]+water["w"]//2==240
assert obj["tDate"]["x"]==230 and obj["tTime"]["x"]==336
assert obj["tDate"]["y"]==5 and obj["tTime"]["y"]==5
# No screenshot-only cloud: native air temperature stays in the header.
# The water icon is ONE integrated drawing: turquoise rim and waves,
# metallic ladder, and a red-mercury thermometer. Keep checking those
# visible features; the rendered-pixel test separately checks the actual PNG.
art=(ROOT/"nextion/scripts/render_nx_home.py").read_text(encoding="utf-8")
assert "text(d,'T° ext:'" not in art
assert "Outdoor: white cloud" not in art
assert "d.rounded_rectangle((*pt(220,57),*pt(269,71))" in art, "pool outline missing"
assert "return (round((x-5)*S),round(y*S))" in art, "water icon not centred"
assert abs(((220-5)+(269-5))/2-(water["x"]+water["w"]/2))<=1, "icon/value center mismatch"
assert "for x in (232,243):" in art, "metallic ladder rails missing"
assert "for y in (61.5,66):" in art, "two water ripples missing"
assert "d.rounded_rectangle((*pt(255,47),*pt(262,65))" in art, "thermometer casing missing"
assert "fill=(250,53,52,255)" in art, "red mercury missing"
assert "d.ellipse((*pt(256,63),*pt(262,69))" in art, "red bulb missing"
# All artwork stays above the live temperature value, beginning at y=73.
assert "d.ellipse((*pt(254,61),*pt(264,71))" in art
assert "d.text((240,89),'99.9°C',font=preview_font(26)" in art
assert "d.text((256,69),'27.3°C'" not in art
assert "text(d,'flow',42,20,18" in art  # approved balanced header brand

source=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
assert "tWaterTemp.txt=globals.vaWaterTemp.txt" in source
assert "tAirTemp.txt=globals.vaAirTemp.txt" in source
assert "ref tWaterTemp" in source and "ref tAirTemp" in source
print("PASS: live pool and outside temperatures retain existing ESP32 globals")
print("PASS: centred pool-temperature icon/value and bold 28px native header")
