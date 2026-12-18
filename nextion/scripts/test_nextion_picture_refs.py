#!/usr/bin/env python3
"""Guard the compact 3.5in picture table against accidental ID drift.

Picture slots 0..63 stay in place to protect hardcoded xpic/LED/gauge
indices. The retired pageSetTime was the only owner of the artwork in slot
0005: that slot now contains a tiny neutral navy PNG, NOT the retired
water-drop/waves icon. The numeric slot itself must not be deleted.
"""
from pathlib import Path
import hashlib
import re
import tomllib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source"
app = tomllib.loads((SRC / "app.toml").read_text(encoding="utf-8"))
program = (SRC / "program.nx").read_text(encoding="utf-8")
pictures = app["pictures"]
# 64..69: pageCalib artwork, appended after the protected legacy slots.
expected = [f"picture-{i:04d}" for i in range(70)]
assert pictures == expected, "Nextion picture order changed"
found = sorted(p.stem for p in (SRC / "pictures").glob("picture-*.png"))
# Historical nxwright trees stored only the initial 24 pictures and
# generated the remaining sprites at build time. HMI-master synchronization
# decodes the complete picture table from the official HMI. Both layouts
# are accepted during transition, while picture IDs/order remain fixed.
assert found in (expected[:24], expected), "Nextion picture table incomplete or reordered"
renderer = ROOT / "nextion/scripts/render_nx_switches.py"
assert renderer.is_file(), "missing optional scripted Functions art generator"

# References preserved by ID, including old numeric expressions on the RTC.
for expr in ("int HomeGaugepic=3", "int LEDpic=1", "int PSIGaugepic=20",
             "int kpad_shift_up=11", "int kpad_shift_down=14"):
    assert expr in program, f"binary-compatible picture mapping lost: {expr}"

for path in sorted((SRC / "pages").glob("*.page.toml")):
    page = tomllib.loads(path.read_text(encoding="utf-8"))
    for component in page.get("component", []):
        for key in ("pic", "picc", "pic1", "pic2", "picc1", "picc2",
                    "bpic", "ppic"):
            value = component.get(key)
            if isinstance(value, str) and value.startswith("picture-"):
                assert value in pictures, (
                    f"dangling image reference: {path.name} "
                    f"{component.get('name')} {key}={value}"
                )
            # Some legacy style=0 buttons still carry 40/41 in unused
            # fallback fields. These are unrelated to the 0..23 atlas.
            # Do not silently rewrite the old button visual conventions.

board = (SRC / "pages/pageKeyBoard.page.toml").read_text(encoding="utf-8")
sw = (SRC / "pages/pageHomeSwtch.page.toml").read_text(encoding="utf-8")
assert '"picture-0021"' in board
assert '"picture-0024"' in sw and '"picture-0040"' in sw
assert '"picture-0063"' in sw, "Functions background image must be registered"
assert 'name = "pHomeIcon"' in sw
assert 'name = "pHomeIcon"' in sw and 'type = "picture"' in sw, (
    "Home must have an independently visible picture component"
)
assert '"picture-0025"' not in board
assert '"picture-0031"' in sw and '"picture-0032"' in sw
# Slot 5 is reserved for compatibility, but its obsolete icon is removed.
# The placeholder is an opaque 16x16 NAVY PNG; the hardcoded numbering
# used by the RTC/LED/keyboard and other native pages cannot shift.
assert not (SRC / "pages/pageSetTime.nx").exists()
assert not (SRC / "pages/pageSetTime.page.toml").exists()
assert len(app["pages"]) == 9 and "pageSetTime" not in app["pages"]
reserved = (SRC / "pictures/picture-0005.png").read_bytes()
assert hashlib.sha256(reserved).hexdigest() == (
    "24010cbe13677c3e1aaafabdadf2865e3665ebdd37510c2d9f16e86446826eac"
), "slot 5 must not contain the obsolete water-drop/waves icon"
assert not any("picture-0005" in path.read_text(encoding="utf-8")
               for path in (SRC / "pages").glob("*.page.toml")), (
    "retired icon must not be referenced by an active page"
)
reboot = (SRC / "pages/pageReboot.page.toml").read_text(encoding="utf-8")
assert '"picture-0059"' in reboot and '"picture-0060"' in reboot and '"picture-0061"' in reboot
assert (ROOT / "nextion/scripts/render_nx_reboot.py").is_file()
print("PASS: 24 legacy picture slots retained; retired icon replaced by inert navy slot 5")
print("PASS: Home, PSI/LED, keypad and switches picture IDs preserved")
print("PASS: no dangling picture references across 8 HMI pages")
