#!/usr/bin/env python3
"""Live outdoor thermometer plus cloud, centred beneath the pump, no 'Air Temperature' text."""
from pathlib import Path
import tomllib
ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/tests/NX4832K035_011/7.0.0/source"
page=tomllib.loads((BASE/"pages/pageHome.page.toml").read_text(encoding="utf-8"))
globals=tomllib.loads((BASE/"pages/globals.page.toml").read_text(encoding="utf-8"))
obj={c["name"]:c for c in page["component"]}
assert "tAirTemp"==page["component"][-1]["name"],"preserve component IDs"
assert "vaAirTemp" in {c["name"] for c in globals["component"]}
assert "vaWaterTemp" in {c["name"] for c in globals["component"]}
assert obj["tAirTemp"]["vscope"]==obj["tWaterTemp"]["vscope"]==1
assert (obj["tAirTemp"]["x"],obj["tAirTemp"]["y"])==(225,213)
assert (obj["tWaterTemp"]["x"],obj["tWaterTemp"]["y"])==(227,56)
assert obj["tAirTemp"]["font"]==obj["tWaterTemp"]["font"]=="Segoe24_MenuItems"
assert obj["tDate"]["x"]==242 and obj["tTime"]["x"]==345
assert obj["tDate"]["y"]<=10 and obj["tTime"]["y"]<=10
art=(ROOT/"nextion/scripts/render_nx_home.py").read_text(encoding="utf-8")
assert "No 'Air Temperature' label" in art
assert "text(d,'Air Temperature'" not in art
assert "d.ellipse((207*S,208*S,220*S,222*S)" in art
assert "d.rounded_rectangle((204*S,216*S,212*S,235*S)" in art
assert "d.line((208*S,221*S,208*S,233*S)" in art
source=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
assert "tWaterTemp.txt=globals.vaWaterTemp.txt" in source
assert "tAirTemp.txt=globals.vaAirTemp.txt" in source
assert "ref tWaterTemp" in source and "ref tAirTemp" in source
print("PASS: live pool and outside temperatures retain existing ESP32 globals")
print("PASS: outdoor cloud+thermometer and NO text heading; status/date remain separated")
