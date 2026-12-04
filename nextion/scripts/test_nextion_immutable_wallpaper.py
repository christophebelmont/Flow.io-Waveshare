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
from anim_ph_thresholds import correct_ph_arc, check_ph_only
from visual_reference_gate import validate_source


def main():
    _, approved_path=validate_source()
    assert ARTWORK == approved_path, (ARTWORK, approved_path)
    with Image.open(approved_path) as image:
        approved=image.convert("RGB")
    assert approved.size==SIZE
    candidate=make_background(approved)
    verify_static_pixels_with_error_injection(approved, candidate)
    assert len(DYNAMIC_WALLPAPER_REGIONS)==20
    from anim_header_live import verify_live_header_only
    from build_anim_candidate import FLOWIO_WAVE
    verify_live_header_only(approved,candidate,FLOWIO_WAVE)
    ph_only = approved.copy()
    count = correct_ph_arc(approved, ph_only)
    check_ph_only(approved, ph_only)
    assert 400 <= count <= 1000, count
    changed=[]
    for name, rect in DYNAMIC_WALLPAPER_REGIONS.items():
        area=ImageChops.difference(approved.crop(rect),candidate.crop(rect))
        if area.getbbox():
            changed.append(name)
    required={
        "approved_real_wave_logo","live_time","live_date",
        "live_outside_temperature","wifi_sample_cleanup",
        "live_water_temperature","water_thermometer_shift",
        "water_wave_removal","ph_needle","ph_pigment_6_9_to_7_0","orp_needle",
        "pressure_needle","ph_value","orp_value","pressure_value",
        "water_meter_litres","ph_bottle_percentage",
        "orp_bottle_percentage","spot_off_frame","approved_filling_elbow",
    }
    assert required==set(DYNAMIC_WALLPAPER_REGIONS), (
        "A mandatory dynamic field was removed or a static object was masked")
    # No entire instruments, PAC, filtration, strips or pool are masked.
    # Only the approved local valve elbow is an explicit static exception.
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
    # Anti-regression: the approved demonstration pH number starts at y154.
    # Clearing only y155+ leaves three visible white ghost dashes above the
    # actual live value. This one native row belongs solely to the LCD.
    for x in range(165, 215):
        rgb=candidate.getpixel((x,154))
        assert min(rgb)<150, ("White ghost above live pH value",x,rgb)
    # The approved rubber duck must retain every solid yellow pixel. The
    # thermometer's bulb is 12px lower while the two white waves are absent.
    a,c=approved.load(),candidate.load()
    protected=0
    for y in range(73,139):
        for x in range(439,521):
            r,g,b=a[x,y]
            if r>135 and g>75 and r-b>80 and g-b>35:
                assert a[x,y]==c[x,y], ("Original duck lost",x,y)
                protected+=1
    assert protected>250, "Insufficient protected rubber duck pixels"
    assert ImageChops.difference(
        approved.crop((309,94,353,171)),
        candidate.crop((309,94,353,171))).getbbox(), (
            "Approved original thermometer has not moved")
    assert ImageChops.difference(
        approved.crop((362,163,463,189)),
        candidate.crop((362,163,463,189))).getbbox(), (
            "White decorative water waves were not removed")
    print("PASS: duck unchanged, original thermometer moved 12px, white waves removed")
    print("PASS: fixed approved Anime wallpaper preserves all stationary pixels")
    assert "approved_filling_elbow" in changed, "Old valve must be replaced on wallpaper"
    print("PASS: only 20 explicitly bounded rectangles may change:",changed)


if __name__ == "__main__":
    main()
