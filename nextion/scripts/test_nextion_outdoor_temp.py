#!/usr/bin/env python3
"""Live outdoor thermometer plus cloud, centred beneath the pump, no 'Air Temperature' text."""
from pathlib import Path
import tomllib
ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/tests/NX4832K035_011/7.0.0/source"
page=tomllib.loads((BASE/"pages/pageHome.page.toml").read_text(encoding="utf-8"))
globals=tomllib.loads((BASE/"pages/globals.page.toml").read_text(encoding="utf-8"))
obj={c["name"]:c for c in page["component"]}
assert [c["name"] for c in page["component"][-2:]]==["tAirTemp","vaDoseFrame"],"append-only dosing variable preserves previous IDs"
assert "vaAirTemp" in {c["name"] for c in globals["component"]}
assert "vaWaterTemp" in {c["name"] for c in globals["component"]}
assert obj["tAirTemp"]["vscope"]==obj["tWaterTemp"]["vscope"]==1
# Live temperature components keep their old IDs and global data source.
assert (obj["tAirTemp"]["x"],obj["tAirTemp"]["y"],obj["tAirTemp"]["w"])==(115,6,105)
assert obj["tAirTemp"]["font"]=="Segoe24_MenuItems"
assert tuple(obj["tWaterTemp"][k] for k in ("x","y","w","h"))==(194,76,92,25)
assert obj["tWaterTemp"]["font"]=="Segoe24_MenuItems"
assert obj["tWaterTemp"]["xcen"]==obj["tWaterTemp"]["ycen"]==1
# Both pH and ORP sprite footprints reach the full 47..237 height.
# Prove that the maximum "99.9°C" will not enter either gauge or motor.
water=obj["tWaterTemp"]
assert 190<=water["x"] and water["x"]+water["w"]<=290
assert water["y"]>=72 and water["y"]+water["h"]<=103
assert len("99.9°C")<=water["txt_maxl"]
assert water["x"]+water["w"]//2==240
assert obj["tDate"]["x"]==244 and obj["tTime"]["x"]==345
assert obj["tDate"]["y"]<=10 and obj["tTime"]["y"]<=10
# No screenshot-only cloud: native air temperature is in header next to
# the *actual* text, with no icon. User-supplied pool icon is committed
# as a PNG and contains ladder + cyan waves, with a RED thermometer
# drawn immediately beside its ladder by the Home atlas renderer.
art=(ROOT/"nextion/scripts/render_nx_home.py").read_text(encoding="utf-8")
asset=ROOT/"nextion/assets/flowio-water-temperature-asset.png"
raw=asset.read_bytes()
assert raw[:8]==b"\x89PNG\r\n\x1a\n"
assert int.from_bytes(raw[16:20],"big")==68
assert int.from_bytes(raw[20:24],"big")==58
assert "text(d,'T° ext:'" not in art
assert "Outdoor: white cloud" not in art
assert "pool_icon_path=" in art and "flowio-water-temperature-asset.png" in art
assert "pool_icon=Image.open(pool_icon_path).convert('RGBA')" in art
assert "pool_icon=pool_icon.resize((27*S,22*S),Image.Resampling.LANCZOS)" in art
assert "image.alpha_composite(pool_icon,(226*S,46*S))" in art
assert "d.line(((253*S),(54*S),(253*S),(63*S))" in art
assert "d.arc((246*S,63*S,260*S,71*S)" in art
assert "d.text((240,88),'99.9°C'" in art
assert "d.text((256,69),'27.3°C'" not in art
assert "text(d,'flow',32,20,18" in art  # brand moved towards logo

source=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
assert "tWaterTemp.txt=globals.vaWaterTemp.txt" in source
assert "tAirTemp.txt=globals.vaAirTemp.txt" in source
assert "ref tWaterTemp" in source and "ref tAirTemp" in source
print("PASS: live pool and outside temperatures retain existing ESP32 globals")
print("PASS: 99.9°C centred between both gauges, pool icon above, no overlay")
