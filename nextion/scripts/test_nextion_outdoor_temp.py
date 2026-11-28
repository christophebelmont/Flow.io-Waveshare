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
# Live temperature components keep their old IDs and global data source.
assert (obj["tAirTemp"]["x"],obj["tAirTemp"]["y"],obj["tAirTemp"]["w"])==(115,6,105)
assert obj["tAirTemp"]["font"]=="Segoe24_MenuItems"
assert (obj["tWaterTemp"]["x"],obj["tWaterTemp"]["y"])==(228,53)
assert obj["tWaterTemp"]["font"]=="SegoeUI_28_B"
assert obj["tWaterTemp"]["w"]>=96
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
assert "image.alpha_composite(pool_icon,(181*S,53*S))" in art
assert "d.line(((218*S),(65*S),(218*S),(76*S))" in art
assert "d.arc((209*S,75*S,226*S,84*S)" in art
assert "text(d,'flow',32,20,18" in art  # brand moved towards logo

source=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
assert "tWaterTemp.txt=globals.vaWaterTemp.txt" in source
assert "tAirTemp.txt=globals.vaAirTemp.txt" in source
assert "ref tWaterTemp" in source and "ref tAirTemp" in source
print("PASS: live pool and outside temperatures retain existing ESP32 globals")
print("PASS: compact header air temperature without T° ext: caption; pool ladder/waves + red thermometer")
