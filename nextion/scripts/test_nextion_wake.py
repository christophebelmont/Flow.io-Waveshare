#!/usr/bin/env python3
"""3.5in Home wake repaint, live values and new gauge/motor atlas."""
from pathlib import Path
import re
import tomllib
ROOT=Path(__file__).resolve().parents[2]
BASE=ROOT/"nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source"
app=tomllib.loads((BASE/"app.toml").read_text(encoding="utf-8"))
assert app["pages"].index("pageHome")==1 and app["rotation"]==90
s=(BASE/"pages/pageHome.nx").read_text(encoding="utf-8")
def evt(name):
    m=re.search(r"(?ms)^on "+re.escape(name)+r":\n(.*?)(?=^on |\Z)",s)
    assert m,name
    return m.group(1)
load=evt("pageHome.load")
post=evt("pageHome.loadend")
leave=evt("pageHome.unload")
update=evt("bUpdateGauge.down")
assert "wup=1" in load and "wup=255" in leave
assert "xpic 0,0,480,320,0,190,HomeGaugepic" in post
for field in ("vaPrvpHPercen","vaPrvOrpPercen","vaPrvWifiLevel","vaPrvPSINid"):
    assert f"{field}.val=-1" in post
for f in ("tWaterTemp","tAirTemp","tTime","tDate"):
    assert f"ref {f}" in post
assert "click bUpdateGauge,1" in post and "click bInjectUpdt,1" in post
assert "xpic 0,47,190,190,0,0,HomeGaugepic" in update
assert "xpic 290,47,190,190,190,0,HomeGaugepic" in update
assert "xpic 205,122,70,70,0,510,HomeGaugepic" in post
assert "xpic 219,136,42,42,350,510,HomeGaugepic" in post
assert "xpic 425,1,43,38,sys1,580,HomeGaugepic" in update
assert "xpic 192,249,96,53,510,0,HomeGaugepic" in update
assert "xpic 192,249,96,53,390,0,HomeGaugepic" in update
assert "vaDoseFrame.val=0" in post
assert "click bInjectUpdt,1" in post
print("PASS: wake fully restores both safety gauges, motor, alarm, RSSI and live temps")
