#!/usr/bin/env python3
"""Apply Origin heater button fix through the authoritative HMI workflow."""
from pathlib import Path
import hmi_reference as hmi

MODEL = "NX8048P050_011"

def patch_page(text):
    start = text.index("on btFill.down:")
    end = text.index("\non ", start + 1)
    old = text[start:end]
    if "printh 23 03 60 11 01" not in old:
        assert "//" in old and "on btFill.up:" not in text
        text = text[:start] + """on btFill.down:
  printh 23 03 60 11 01

on btFill.up:
  vaPrevStates.val=-1
  click bUpdateBt,1
""" + text[end:]
    old_bits = "// bit 12\n    sys1=globals.vaStates.val\n    sys1=sys1/8192"
    new_bits = "// bit 11: actual heater state\n    sys1=globals.vaStates.val\n    sys1=sys1/2048"
    if old_bits in text:
        text = text.replace(old_bits, new_bits, 1)
    assert new_bits in text
    assert "on btFill.up:" in text
    return text

def main():
    hmi.prepare(MODEL)
    page = hmi.EDIT_ROOT / MODEL / "source/pages/pageHome.nx"
    text = page.read_text(encoding="utf-8")
    page.write_text(patch_page(text), encoding="utf-8")
    hmi.apply(MODEL)

if __name__ == "__main__":
    main()
