#!/usr/bin/env python3
"""Fast, definitive no-redraw test: approved-left art plus small live-data holes.

Build the static wallpaper directly without HMI/nxwright. Do not compare it to
an earlier CI preview or an independently generated image. Every pixel outside
the declared small dynamic zones must equal the actual Git-pinned artwork.
"""
from __future__ import annotations

from PIL import Image, ImageChops
from anim_reference_patches import (
    DYNAMIC_WALLPAPER_REGIONS, SIZE,
    assert_stationary_artwork_preserved,
    verify_static_pixels_with_error_injection,
)
from build_anim_candidate import ARTWORK, make_background
from visual_reference_gate import validate_source


def main():
    _, approved_path=validate_source()
    assert ARTWORK == approved_path, (ARTWORK, approved_path)
    with Image.open(approved_path) as image:
        approved=image.convert("RGB")
    assert approved.size==SIZE
    candidate=make_background(approved)
    verify_static_pixels_with_error_injection(approved, candidate)
    assert len(DYNAMIC_WALLPAPER_REGIONS)==14
    changed=[]
    for name, rect in DYNAMIC_WALLPAPER_REGIONS.items():
        area=ImageChops.difference(approved.crop(rect),candidate.crop(rect))
        if area.getbbox():
            changed.append(name)
    required={
        "live_time","live_date","live_outside_temperature",
        "live_water_temperature","ph_needle","orp_needle",
        "pressure_needle","ph_value","orp_value","pressure_value",
        "water_meter_litres","ph_bottle_percentage",
        "orp_bottle_percentage","spot_off_frame",
    }
    assert required==set(DYNAMIC_WALLPAPER_REGIONS), (
        "A mandatory dynamic field was removed or a static object was masked")
    # No entire instruments or valve, PAC, filtration, strips or pool are masked.
    for rect in (
        (490,220,626,312), (18,193,142,316), (106,43,270,193),
        (541,42,691,195), (660,192,780,327), (322,209,477,314),
        (592,382,790,448),
    ):
        for mutable in DYNAMIC_WALLPAPER_REGIONS.values():
            if mutable[0]<=rect[0] and mutable[1]<=rect[1] and \
               mutable[2]>=rect[2] and mutable[3]>=rect[3]:
                raise AssertionError(f"Forbidden full equipment masking: {rect}")
    assert len(changed)>=12, ("Demo values were not extracted from wallpaper",changed)
    print("PASS: fixed approved Anime wallpaper preserves all stationary pixels")
    print("PASS: only 14 explicit text/needle/light rectangles may change:",changed)


if __name__ == "__main__":
    main()
