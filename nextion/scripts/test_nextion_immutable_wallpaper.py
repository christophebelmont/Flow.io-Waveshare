#!/usr/bin/env python3
"""Check exact owner's latest 800x480 Anime PNG and bounded live-data underlays."""
from __future__ import annotations
import hashlib
from PIL import Image, ImageChops
from anim_reference_patches import (
    DYNAMIC_WALLPAPER_REGIONS, SIZE,
    assert_stationary_artwork_preserved,
    verify_static_pixels_with_error_injection,
)
from build_anim_candidate import (ARTWORK, LIVE_WALLPAPER, APPROVED_SHA256,
                                  LIVE_WALLPAPER_SHA256)
from visual_reference_gate import validate_source

def main():
    _, approved_path = validate_source()
    assert ARTWORK == approved_path
    assert hashlib.sha256(ARTWORK.read_bytes()).hexdigest()==APPROVED_SHA256
    assert hashlib.sha256(LIVE_WALLPAPER.read_bytes()).hexdigest()==LIVE_WALLPAPER_SHA256
    with Image.open(approved_path) as fp:
        approved=fp.convert("RGB")
    assert approved.size == SIZE == (800,480)
    with Image.open(LIVE_WALLPAPER) as fp:
        underlay=fp.convert("RGB")
    assert_stationary_artwork_preserved(approved,underlay)
    # Owner explicitly required EXACTLY identical bottle bodies. Compare
    # the bright exterior silhouette from y=318 through bottom y=368.
    # Yellow and blue liquids differ, but the body shape does not.
    # Centers are 81px apart; excluded caps/tubes may route differently.
    for y in range(318,369):
        for x in range(129,197):
            left = max(underlay.getpixel((x,y))) > 90
            right = max(underlay.getpixel((x+81,y))) > 90
            assert left==right, ("pH/ORP bottle geometry differs",x,y)
    assert DYNAMIC_WALLPAPER_REGIONS["matched_doser_bottle"]==(210,307,276,369)
    # The approved artist preview included two white demonstration underscores
    # directly beneath the live pH value. They must never survive in the
    # actual native background (or reappear each time xpic refreshes the dial).
    # All edits remain strictly inside the 49x7 pH glass inset (170:219,170:177).
    sample=(170,170,219,177)
    ghosts=sum(1 for x in range(170,219) if min(approved.getpixel((x,175)))>180)
    assert ghosts>=20,("Expected historical pH underscore sample missing",ghosts)
    for y in range(sample[1],sample[3]):
        for x in range(sample[0],sample[2]):
            assert max(underlay.getpixel((x,y)))<90,("Static pH dash survived",x,y)
    # Regression: the baked, skewed red shaft and white hub had survived in
    # the static image. Native xpic must reveal only clean navy backdrop.
    # Numeric tick 700 above (y<82) and ORP title below (y>=128) are protected.
    assert DYNAMIC_WALLPAPER_REGIONS["orp_needle"]==(598,76,639,126)
    assert underlay.crop((598,68,645,82)).tobytes() == approved.crop((598,68,645,82)).tobytes()
    for y in range(83,125):
        for x in range(604,637):
            r,g,b=underlay.getpixel((x,y))
            assert not (min(r,g,b)>150), ("Static white ORP hub remains",x,y,(r,g,b))
            assert not (r>75 and r>g*1.4 and r>b*1.25), (
                "Static red ORP needle remains",x,y,(r,g,b))
    assert underlay.getpixel((620,116))[0]<35, "Static ORP axis still has baked graphics"
    # Historical artwork regression only: never invoke the active fabrication gate.
    candidate=underlay.copy()
    verify_static_pixels_with_error_injection(approved,candidate)
    assert len(DYNAMIC_WALLPAPER_REGIONS)==26
    expected=set("""approved_real_wave_logo live_time live_date live_outside_temperature wifi_sample_cleanup
      live_water_temperature water_thermometer_shift water_wave_removal
      ph_needle ph_pigment_6_9_to_7_0 orp_needle pressure_needle ph_value
      orp_value pressure_value water_meter_litres ph_bottle_percentage
      orp_bottle_percentage matched_doser_bottle spot_off_frame approved_filling_elbow
      pac_setpoint_digits filtration_power_switch ph_power_switch
      orp_power_switch pac_power_switch""".split())
    assert set(DYNAMIC_WALLPAPER_REGIONS)==expected
    for rect in ((490,220,626,312),(18,193,142,316),(106,43,270,193),
                 (541,42,691,195),(660,192,780,327),(322,209,477,314),
                 (592,382,790,448)):
        for mask in DYNAMIC_WALLPAPER_REGIONS.values():
            assert not (mask[0]<=rect[0] and mask[1]<=rect[1] and
                        mask[2]>=rect[2] and mask[3]>=rect[3]),rect
    changed={key for key,rect in DYNAMIC_WALLPAPER_REGIONS.items()
             if ImageChops.difference(approved.crop(rect),candidate.crop(rect)).getbbox()}
    for key in ("live_time","live_date","live_water_temperature",
                "pac_setpoint_digits","approved_filling_elbow",
                 "filtration_power_switch","ph_power_switch",
                 "orp_power_switch","pac_power_switch"):
        assert key in changed,(key,changed)
    # Conserve every duck pixel and all surrounding stationary metal/3D assets.
    for y in range(75,115):
        for x in range(455,501):
            if not any(x0<=x<x1 and y0<=y<y1
                       for x0,y0,x1,y1 in DYNAMIC_WALLPAPER_REGIONS.values()):
                assert candidate.getpixel((x,y))==approved.getpixel((x,y)),(x,y)
    print("PASS: new owner-approved Anime SHA verified, untouched art pixel-locked")
    print("PASS: bounded 26-field extraction; no full wallpaper redraw")

if __name__=="__main__":
    main()
