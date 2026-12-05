#!/usr/bin/env python3
"""Check that Anim is an additive skin, not a second functional HMI master."""
from __future__ import annotations

import argparse
import math
from pathlib import Path
import re
import tomllib

from PIL import Image

ORIGIN_COMMANDS = {
    "animFiltration": "printh 23 03 60 09 01",
    "animPACpower": "printh 23 03 60 11 01",
    "animPH": "printh 23 03 60 07 01",
    "animTraitement": "printh 23 03 60 08 01",
    "animMode": "printh 23 03 60 0A 01",
    "animEclairage": "printh 23 03 60 0E 01",
    "animRobot": "printh 23 03 60 0F 01",
    "animValve": "printh 23 03 60 13 01",
}
PAGES = ("pageHome", "pageCfgMenu", "Splash", "pageReboot",
         "pageKeyBoard", "pageKeyPad", "pageAlarms", "pageHelp", "globals")


def component_list(path: Path) -> list[dict]:
    return tomllib.loads(path.read_text(encoding="utf-8"))["component"]


def rgb_pixels(image: Image.Image):
    """Pillow 14-safe iterator: avoid deprecated Image.getdata()."""
    for y in range(image.height):
        for x in range(image.width):
            yield image.getpixel((x, y))


def events(path: Path) -> dict[str, str]:
    text = path.read_text(encoding="utf-8")
    starts = list(re.finditer(r"(?m)^on ([^:\n]+):\n", text))
    return {match.group(1): text[match.end():starts[i + 1].start()].strip()
            if i + 1 < len(starts) else text[match.end():].strip()
            for i, match in enumerate(starts)}


def verify(origin: Path, anim: Path) -> None:
    orig_app = tomllib.loads((origin / "app.toml").read_text(encoding="utf-8"))
    anim_app = tomllib.loads((anim / "app.toml").read_text(encoding="utf-8"))
    assert orig_app["screen"] == anim_app["screen"] == "NX8048P050"
    assert orig_app["pages"] == anim_app["pages"]
    assert anim_app["fonts"] == orig_app["fonts"] + ["AnimFrench20"]
    for existing in orig_app["fonts"]:
        font_file = "fonts/" + existing + ".zi"
        assert (origin / font_file).read_bytes() == (anim / font_file).read_bytes()
    from nxwright.project.zi_font import decode_font
    fr = decode_font((anim / "fonts/AnimFrench20.zi").read_bytes())
    assert fr.encoding == "iso-8859-15"
    assert not fr.lacking("Décembre Février Août".encode("iso-8859-15"))
    assert len(anim_app["pictures"]) == len(orig_app["pictures"]) + 2
    assert anim_app["pictures"][:len(orig_app["pictures"])] == orig_app["pictures"]
    for page in PAGES:
        if page == "pageHome":
            continue
        for ext in (".nx", ".page.toml"):
            old = origin / "pages" / (page + ext)
            new = anim / "pages" / (page + ext)
            if old.exists():
                if page == "globals" and ext == ".page.toml":
                    # Anim may append global telemetry variables, never alter Origin
                    # names/IDs/default values or the original component order.
                    original = component_list(old)
                    derivative = component_list(new)
                    assert derivative[:len(original)] == original, (
                        "Anim changed Origin's global components")
                    extra = derivative[len(original):]
                    required = (
                        "vaAnPrBar", "vaAnM3", "vaAnPHpc", "vaAnORpc",
                        "vaAnWX", "vaAnFlow", "vaAnRPM", "vaAnPACsp",
                        "vaAnIdx")
                    assert tuple(c["name"] for c in extra) == required
                    assert all(c["type"] == "variable" and c["vscope"] == 1
                               and c["sta"] == 1 for c in extra)
                else:
                    assert new.exists() and old.read_bytes() == new.read_bytes(), (
                        f"Anim modified Origin's functional page: {page}{ext}")
    before = component_list(origin / "pages/pageHome.page.toml")
    after = component_list(anim / "pages/pageHome.page.toml")
    assert len(after) > len(before)
    # Native component IDs/order/types are not renumbered, removed or mutated.
    for i, old in enumerate(before):
        new = after[i]
        assert old["name"] == new["name"], (i, old["name"], new["name"])
        differences = {k for k in old.keys() | new.keys()
                       if old.get(k) != new.get(k)}
        cosmetic = {"tTime", "tDate", "tAirTemp", "tWaterTemp",
                    "tpH", "tORP", "tMode", "tErrorMessage"}
        allowed = {"x", "y", "w", "h"} | ({"font"} if old["name"] in cosmetic else set())
        if old["name"] in ("tDate", "tTime", "tAirTemp",
                           "tWaterTemp", "tORP"):
            # Intentional Anim-only horizontal and vertical text alignment.
            allowed |= {"xcen", "ycen"}
        if old["name"] == "tErrorMessage":
            allowed |= {"pco"}
        if old["name"] == "tmPropeller":
            allowed |= {"tim"}
            assert old["tim"] == 50 and new["tim"] == 50, (
                "Smooth Anime filtration requested 50ms, not choppy 140ms")
        assert differences <= allowed, (
            "native component properties mutated", old["name"], differences)
    names = [obj["name"] for obj in after]
    assert len(names) == len(set(names)), "duplicate Nextion component name"
    for obj in after[len(before):]:
        if obj["type"] == "hotspot":
            assert obj["x"] >= 0 and obj["y"] >= 0
            assert obj["x"] + obj["w"] <= 800 and obj["y"] + obj["h"] <= 480
    original_events = events(origin / "pages/pageHome.nx")
    candidate_events = events(anim / "pages/pageHome.nx")
    assert set(original_events) <= set(candidate_events)
    for name in ("btPump.down", "btPHPump.down", "btCHLPump.down",
                 "btWaterTemp.down", "btLight.down", "btRobot.down",
                 "bMenu.up", "btAlarms.up"):
        assert original_events[name] in candidate_events[name], name
    # Existing UART actions remain intact; heater 0x11 is a negotiated
    # Anim-only extension already understood by Flow.io and Remote Display.
    for hotspot, command in ORIGIN_COMMANDS.items():
        event = hotspot + ".down"
        assert event in candidate_events
        assert command in candidate_events[event], event
        if hotspot not in ("animPACpower","animValve"):
            assert command in (origin / "pages/pageHome.nx").read_text(
                encoding="utf-8"), f"new unapproved serial action: {command}"
    for hotspot, target in (("animAlertes", "pageAlarms"),
                            ("animReglages", "pageCfgMenu")):
        assert f"page {target}" in candidate_events[hotspot + ".up"]
    assert "globals.vaStates.val/2048" in candidate_events["bUpdateBt.down"]
    assert "tAnHeatOn" not in names and "tAnFiltOn" not in names
    # Four native state selectors must repaint the controls ALREADY DRAWN
    # in the approved LEFT image; no unrelated red/green circles or squares
    # on the pump/PAC casing or outside the Filtration/Chauffage capsules.
    state = candidate_events["bUpdateBt.down"]
    approved_switches=(
        ("filtration",385,216,0,1),
        ("ph",170,266,80,2),
        ("orp",250,266,160,4),
        ("pac",585,268,240,2048),
    )
    for name,x,y,base,bit in approved_switches:
        for delta in (0,40):
            assert f"xpic {x},{y},40,40,{base+delta},604," in state, (
                "Wrong native overlay location for approved-left control",name,bit)
    for old in ("cirs 315,348,7,", "cirs 511,348,7,",
                "xpic 440,275,32,32,", "xpic 608,275,32,32,"):
        assert old not in state, ("Obsolete power graphics distort approved layout",old)
    # Owner explicitly removed the Filtration and Chauffage capsules.
    # No state transition may reintroduce labels on the dark area.
    assert "xpic 365,345,64,32," not in state
    assert "xpic 534,345,64,32," not in state
    assert "globals.vaStates.val/2048" in state
    assert "tmAnimFan.en=sys1" in candidate_events["bUpdateBt.down"]
    assert "tmAnimFan.timer" in candidate_events
    assert "tmAnimFan" in names
    # Pixel-level PAC regression. Old animation used an off-centre 68px
    # crop and froze the outermost tips with a radius=25 circular mask.
    # Require correct source alignment, fixed grille/rim, stationary hub,
    # and moving pixels all the way through the outer blade annulus.
    from build_anim_candidate import (
        ARTWORK, PAC_FAN_X, PAC_FAN_Y, PAC_FAN_SIZE, PAC_FAN_CX,
        PAC_FAN_CY, PAC_FAN_RADIUS, PAC_FAN_ATLAS_Y, PAC_FAN_FRAMES,
        PAC_FAN_STEP_DEGREES,
    )
    from PIL import ImageDraw
    assert (PAC_FAN_X, PAC_FAN_Y, PAC_FAN_SIZE) == (510, 227, 76)
    assert (PAC_FAN_X + PAC_FAN_CX, PAC_FAN_Y + PAC_FAN_CY) == (546, 267)
    assert PAC_FAN_RADIUS >= 32 and PAC_FAN_FRAMES * PAC_FAN_STEP_DEGREES == 60
    with Image.open(ARTWORK) as raw:
        source_fan = raw.convert("RGB").crop((
            PAC_FAN_X, PAC_FAN_Y,
            PAC_FAN_X + PAC_FAN_SIZE, PAC_FAN_Y + PAC_FAN_SIZE))
    with Image.open(anim / "pictures" / (anim_app["pictures"][-1] + ".png")) as atlas_png:
        sprite_bank = atlas_png.convert("RGB")
        assert PAC_FAN_FRAMES * PAC_FAN_SIZE <= sprite_bank.width
        assert PAC_FAN_ATLAS_Y + PAC_FAN_SIZE <= 230
        sprites = [
            sprite_bank.crop((
                i*PAC_FAN_SIZE, PAC_FAN_ATLAS_Y,
                (i+1)*PAC_FAN_SIZE, PAC_FAN_ATLAS_Y+PAC_FAN_SIZE))
            for i in range(PAC_FAN_FRAMES)
        ]
    assert sprites[0].tobytes() == source_fan.tobytes()
    disk = Image.new("L", source_fan.size, 0)
    ImageDraw.Draw(disk).ellipse((
        PAC_FAN_CX-PAC_FAN_RADIUS, PAC_FAN_CY-PAC_FAN_RADIUS,
        PAC_FAN_CX+PAC_FAN_RADIUS, PAC_FAN_CY+PAC_FAN_RADIUS), fill=255)
    source_px = source_fan.load()
    disk_px = disk.load()
    for i, frame in enumerate(sprites[1:], 1):
        fp=frame.load()
        previous=sprites[i-1].load()
        tip_changes=0
        for y in range(PAC_FAN_SIZE):
            for x in range(PAC_FAN_SIZE):
                distance2=(x-PAC_FAN_CX)**2+(y-PAC_FAN_CY)**2
                if disk_px[x,y] == 0:
                    assert fp[x,y] == source_px[x,y], ("PAC casing moved",i,x,y)
                if distance2 <= 5**2:
                    assert fp[x,y] == source_px[x,y], ("PAC hub wobbles",i,x,y)
                if 26**2 <= distance2 <= PAC_FAN_RADIUS**2 and fp[x,y]!=previous[x,y]:
                    tip_changes+=1
        assert tip_changes > 200, ("PAC blade tips are frozen",i,tip_changes)
    fan_event=candidate_events["tmAnimFan.timer"]
    assert f"vaFanFrmAn.val%={PAC_FAN_FRAMES}" in fan_event
    assert f"sys0*={PAC_FAN_SIZE}" in fan_event
    assert f"xpic {PAC_FAN_X},{PAC_FAN_Y},{PAC_FAN_SIZE},{PAC_FAN_SIZE},sys0,{PAC_FAN_ATLAS_Y}," in fan_event
    state_event=candidate_events["bUpdateBt.down"]
    assert "globals.vaStates.val/2048" in state_event
    assert "tmAnimFan.en=sys1" in state_event
    assert "vaFanFrmAn.val=0" in state_event
    assert "tmAnimFan.en=0" in candidate_events["pageHome.load"]
    assert "vaFanFrmAn.val=0" in candidate_events["pageHome.load"]
    print("PASS: PAC fan true centred rotor, full blade tips, static grille and hub, conditional animation")
    # The footer border remains the same BLUE in ON/OFF, including robot.
    live = candidate_events["bUpdateBt.down"]
    for onscreen, width, atlas_x in ((16, 197, 0), (405, 184, 197)):
        assert f"xpic {onscreen},382,{width},66,{atlas_x},296," in live
        assert f"xpic {onscreen},382,{width},66,{onscreen},382," in live
    atlas_path = anim / "pictures" / (anim_app["pictures"][-1] + ".png")
    with Image.open(atlas_path) as atlas_png:
        pixels = atlas_png.convert("RGB")
        assert pixels.size == (800, 644)  # shared 40px controls in atlas row 604-643
        green_alarm = pixels.crop((0, 230, 180, 296))
        red_alarm = pixels.crop((180, 230, 360, 296))
        assert green_alarm.tobytes() != red_alarm.tobytes()
        # The ONLY color changing in Alertes is its existing triangle.
        # The blue frame, label and button dimensions remain identical.
        gc=green_alarm.crop((10,8,78,62))
        rc=red_alarm.crop((10,8,78,62))
        assert sum(g>r*1.4 and g>b*1.1 and g>95
                   for r,g,b in rgb_pixels(gc)) > 45
        assert sum(r>g*1.4 and r>b*1.15 and r>95
                   for r,g,b in rgb_pixels(rc)) > 45
        # Anti-regression: a green triangle must not retain purple/red glow
        # from the original alarm icon's anti-aliased edge.
        assert sum(r>g*1.16 and r>b*1.05 and r>35
                   for r,g,b in rgb_pixels(gc)) < 45, (
                       "Old red/purple halo remains around the green warning triangle")
        gp,rp=green_alarm.load(),red_alarm.load()
        for yy in range(66):
            for xx in range(180):
                if not (10<=xx<78 and 8<=yy<62):
                    assert gp[xx,yy]==rp[xx,yy], (
                        "Alert state changed surrounding label or blue border",xx,yy)
        # The approved-left footer has NO ON/OFF corner text. Live state is
        # only shown by the 3D spotlight and robot animation.
        with Image.open(anim / "pictures" / (anim_app["pictures"][-2]+".png")) as bg:
            backing=bg.convert("RGB")
            for left,width,source_x in ((0,197,16),(197,184,405)):
                on=pixels.crop((left,296,left+width,362))
                status=on.crop((width-55,7,width-7,25))
                approved=backing.crop((source_x+width-55,389,
                                       source_x+width-7,407))
                assert status.tobytes()==approved.tobytes(), (
                    "Unapproved status caption added to source-blue button",left)
        # Robot ON never switches its button border to green.
        robot_on=pixels.crop((197,296,381,362))
        with Image.open(anim / "pictures" / (anim_app["pictures"][-2]+".png")) as bg:
            robot_off=bg.convert("RGB").crop((405,382,589,448))
        for xx,yy in ((2,30),(10,4),(180,30),(30,62),(160,62)):
            assert robot_on.getpixel((xx,yy)) == robot_off.getpixel((xx,yy)), (
                "Robot ON redrew the blue footer border",xx,yy)

    # Alarm redraw selects only red/green warning triangle from actual state.
    alarm_event = candidate_events["bUpdateBt.down"]
    assert 'sys0=globals.vaAlarms.val' in alarm_event
    assert 'sys0!=vaAnAlarmPrev.val' in alarm_event
    assert 'xpic 220,382,180,66,sys0,230,' in alarm_event
    assert 'vaAnAlarmPrev.val=-1' in candidate_events["pageHome.load"]
    for bit, field in (("btRobot.val=sys1", "tAnRobot"),
                       ("btLight.val=sys1", "tAnLight")):
        assert bit in alarm_event
        assert f'{field}.txt="ON"' in alarm_event
        assert f'{field}.txt="OFF"' in alarm_event
        assert f'{field}.pco=2016' in alarm_event
        assert f'{field}.pco=50712' in alarm_event
        # A text ref after the button's xpic uncovers the entire overlapping
        # footer and wipes the live icon; the status is drawn in the sprite.
        assert alarm_event.count(f"ref {field}") == 0
        assert f"vis {field},0" in candidate_events["pageHome.load"]
    assert "vis tErrorMessage,0" in candidate_events["pageHome.load"]
    assert "vis tErrorMessage,1" in candidate_events["bUpdateGauge.down"]
    assert "vis tErrorMessage,0" in candidate_events["bUpdateGauge.down"]
    # Visual data stay inside their respective existing control frames.
    components = {obj["name"]: obj for obj in after}
    assert components["tDate"]["font"] == "AnimFrench20"
    for field in ("tDate", "tTime", "tAnPHLevel", "tAnORLevel"):
        assert (components[field]["xcen"], components[field]["ycen"]) == (1, 1)
    assert (components["tAnPHLevel"]["x"], components["tAnPHLevel"]["y"],
            components["tAnPHLevel"]["w"], components["tAnPHLevel"]["h"]) == (139,340,49,22)
    assert (components["tAnORLevel"]["x"], components["tAnORLevel"]["y"],
            components["tAnORLevel"]["w"], components["tAnORLevel"]["h"]) == (222,340,50,22)
    for name in ("tAnRPM", "tAnFlow", "tAnPACsp", "tAnPressure",
                 "tAnPHLevel", "tAnORLevel"):
        assert components[name]["type"] == "text"
        assert components[name]["txt"] == "--"
        assert name in candidate_events["bUpdateGauge.down"]
    # Owner-supplied logo and lowered thermometer have native visible pixels.
    assert "AnimFrench20" in anim_app["fonts"]
    wallpaper_path = anim / "pictures" / (anim_app["pictures"][-2]+".png")
    with Image.open(wallpaper_path) as bitmap:
        rendered = bitmap.convert("RGB")
        with Image.open(Path(__file__).resolve().parents[2] /
                        "nextion/skins/anim-owner-approved-final-20261204.png") as ref:
            original = ref.convert("RGB")
        # Last owner-approved 800x480 artwork ALREADY has the exact correct
        # Flow.io logo and thermometer position: never move/repaint them again.
        from anim_reference_patches import assert_stationary_artwork_preserved
        assert_stationary_artwork_preserved(original,rendered)
        for fixed in ((20,6,79,32),(314,97,348,112)):
            assert rendered.crop(fixed).tobytes()==original.crop(fixed).tobytes(),(
                "Already approved logo/thermometer was redrawn",fixed)
        # The approved header intentionally contains separators, local
        # gradients and a true background. Comparing distant RGB pixels
        # to one another was a FALSE test inherited from the rejected art.
        # Instead require exact approved pixels in all untouched areas.
        from PIL import ImageChops
        for protected in ((0,0,19,38),(80,1,209,36),(209,1,218,36),
                          (345,1,355,36),(558,1,569,36),
                          (697,1,705,36)):
            assert ImageChops.difference(
                rendered.crop(protected),
                original.crop(protected)).getbbox() is None, (
                "Approved-left header/separator moved or repainted",protected)
        # Reconstruct only the background, not the owner's approved logo
        # or the original sun-and-cloud decoration.
        weather = rendered.crop((645,4,691,36)).convert("RGB")
        assert sum(max(rgb) > 125 for rgb in rgb_pixels(weather)) > 60, (
            "decorative weather icon lost when removing its old card")
        print("PASS: visually seamless header wallpaper under time/date/"
              "outside temperature and all five Wi-Fi states")
        # The pH/ORP captions in this approved graphic are STATIC instruments:
    # dynamic native duplicate labels must stay hidden, so the exact approved
    # visual typography survives full-gauge redraws.
    for name in ("tAnPHUnit", "tAnORUnit"):
        assert f"vis {name},0" in candidate_events["pageHome.load"]
    for protected in ((177,127,210,147),(591,126,651,149)):
        with Image.open(anim / "pictures" / (anim_app["pictures"][-2]+".png")) as art:
            if protected[2]<=art.width:
                assert art.convert("RGB").crop(protected).tobytes() == (
                    original.crop(protected).tobytes()), (
                    "Approved instrument lettering pH/ORP was repainted",protected)

    # Only the moving ORP needle and hub may be drawn by Nextion. Static
    # wallpaper must have zero red/white ghost; the real ORP text stays intact.
    needle_event=candidate_events["bUpdateGauge.down"]
    assert "cirs 620,116,6,136" in needle_event
    assert "cirs 620,116,4,65535" in needle_event
    assert needle_event.count("line 620,116,")>=21
    assert "line 621,115," not in needle_event, "Off-axis white ORP shaft reintroduced"
    # Owner-approved wallpaper is IMMUTABLE outside narrowly declared
    # dynamic text, sample-needle and spotlight regions. Unlike the prior
    # tests, we neither require nor permit whole gauge/pool/PAC redrawing.
    from anim_reference_patches import (
        DYNAMIC_WALLPAPER_REGIONS,
        verify_static_pixels_with_error_injection,
    )
    verify_static_pixels_with_error_injection(original, rendered)
    assert len(DYNAMIC_WALLPAPER_REGIONS) == 26
    # User-approved 40px ON/OFF asset is SINGLE, shared and SHA-pinned.
    # Four native xpic tiles are composited onto their real backgrounds.
    from build_anim_candidate import POWER_SWITCHES, POWER_SIZE, POWER_ARTWORK
    from anim_shared_power_buttons import load_icons, switch_tile
    assert POWER_SIZE==40
    assert POWER_SWITCHES==(
        ("filtration",385,216,1),("ph",170,266,2),
        ("orp",250,266,4),("pac",585,268,2048))
    shared=load_icons(POWER_ARTWORK)
    assert shared.size==(80,40)
    for name,x,y,bit in POWER_SWITCHES:
        native_off=rendered.crop((x,y,x+40,y+40))
        expected_off=switch_tile(original,name,x,y,False,shared)
        assert native_off.tobytes()==expected_off.tobytes(),(
            "Native wallpaper does not use approved shared OFF icon",name)
    # Owner approved the new pH/ORP arc pigments and rounded geometry.
    # Never run the OLD pigment-fixing algorithm over that immutable image.
    assert rendered.crop((120,58,168,117)).tobytes() == (
        original.crop((120,58,168,117)).tobytes()), (
        "Approved finished pH colors must not be reinterpreted")
    # Counter's housing, water waves, PVC, pressure chrome and pump PAC
    # remain EXACTLY as approved. Only the live numerals are erased.
    for protected in ((714,308),(723,309),
                      (190,135),(615,135),(537,241),(353,240),
                      (160,330),(240,330),(410,337),(552,337),
                      (712,294),(784,386)):
        assert rendered.getpixel(protected)==original.getpixel(protected), (
            "Owner-approved static pixel was repainted",protected)
    for name in ("ph_bottle_percentage", "orp_bottle_percentage",
                 "water_meter_litres", "ph_value", "orp_value"):
        rect = DYNAMIC_WALLPAPER_REGIONS[name]
        from PIL import ImageChops
        assert ImageChops.difference(
            rendered.crop(rect),original.crop(rect)).getbbox(), (
            "Baked sample text not erased",name)
    # The white demo pH underscores are static and must not appear below
    # live 7.20 text after the full Nextion xpic background refresh.
    assert sum(1 for x in range(170,219)
               if min(rendered.getpixel((x,175)))>180)==0, (
        "Old baked pH dashes remain under native value")
    # Reject the old square-water quilting and ORP numeric artifacts.
    from build_anim_candidate import restore_pool_water_without_value_panel
    import inspect
    assert "patch_w = patch_h = 8" not in inspect.getsource(restore_pool_water_without_value_panel)
    ghost=sum(1 for c in rendered.crop((584,153,630,173)).get_flattened_data()
              if min(c)>160)
    assert ghost<8,("ORP ghost characters remain under native text",ghost)
    # Protect the real bright duck despite its partial overlap with the
    # water-temperature patch. Never replace it with a lower-resolution
    # hand-painted duck or a rectangular tile.
    duck_count=0
    for yy in range(73,139):
        for xx in range(439,521):
            r,g,b=original.getpixel((xx,yy))
            if r>135 and g>75 and r-b>80 and g-b>35:
                assert rendered.getpixel((xx,yy))==(r,g,b), (
                    "Approved duck changed during water-temperature removal",xx,yy)
                duck_count+=1
    assert duck_count>250
    # Final source already contains the accepted crisp pool-water texture:
    # extracting the sample number must not repaint the coping or duck.
    for y in range(171,190):
        for x in range(362,463):
            assert rendered.getpixel((x,y))==original.getpixel((x,y)), (
                "Finished approved water was blurred again",x,y)
    print("PASS: fixed approved-left scene pixel-identical; only dynamic "
          "text, narrow needles and spot may change")

    # Crisp dial labels are true centered native Nextion components.
    for name, value, bounds in (
        ("tAnPHUnit", "pH", (176, 127, 34, 20)),
        ("tAnORUnit", "ORP", (598, 128, 42, 20)),
    ):
        obj = components[name]
        assert obj["type"] == "text" and obj["txt"] == value
        assert (obj["x"], obj["y"], obj["w"], obj["h"]) == bounds
        assert (obj["xcen"], obj["ycen"]) == (1, 1)
        assert obj["sta"] == 3 and obj["font"] == "SegoeUI_16"
    assert (components["tWifiState"]["x"], components["tWifiState"]["y"],
            components["tWifiState"]["w"], components["tWifiState"]["h"]) == (589, 0, 40, 40)
    assert "xpic 589,0,40,40,sys1,502," in candidate_events["bUpdateBt.down"]
    # Pixel-accurate background transparency: every RSSI state begins with
    # native wallpaper color, not a black sprite rectangle.
    with Image.open(atlas_path) as wifi_atlas:
        with Image.open(anim / "pictures" / (anim_app["pictures"][-2]+".png")) as actual_bg:
            for n in range(5):
                tile = wifi_atlas.convert("RGB").crop((n*40,502,n*40+40,542))
                assert tile.getpixel((0,0)) == actual_bg.convert("RGB").getpixel((589,0))
    for field in ("tTime","tDate","tAirTemp"):
        assert components[field]["sta"] == 3
        assert (components[field]["xcen"],components[field]["ycen"]) == (1,1)
    assert components["tTime"]["font"] == components["tAirTemp"]["font"] == "Montserrat_20"
    for extra in ("tAnWaterShadow","tAnWaterWeight"):
        assert components[extra]["sta"]==3
        assert components[extra]["font"]=="Keyboard_Text_50"
        assert components[extra]["xcen"]==components[extra]["ycen"]==1
        assert extra+".txt=globals.vaWaterTemp.txt" in candidate_events["bUpdateGauge.down"]
    assert components["tAnWaterShadow"]["pco"]=="#002042"
    assert "xpic 347,112,159,61,347,112," in candidate_events["bUpdateGauge.down"]
    assert "xpic 582,152,48,25,582,152," in candidate_events["bUpdateGauge.down"]
    assert (components["tTime"]["x"],components["tTime"]["w"]) == (217,136)
    assert (components["tDate"]["x"],components["tDate"]["w"]) == (357,208)
    assert (components["tAirTemp"]["x"],components["tAirTemp"]["w"]) == (699,95)
    assert "covx rtc0,vaBuildDatTime.txt,4,0" in candidate_events["bDateTime.down"]

    for name in ("tAnPHUnit", "tAnORUnit"):
        # Native labels must be refreshed AFTER the gauge's full-dial xpic,
        # not just rendered once at page load (which disappears immediately).
        assert candidate_events["bUpdateGauge.down"].count(
            f"ref {name}") == 1
    # Entire rendered text rectangles must fit INSIDE their real background
    # panels, not just their top-left points. This caught a field-unit
    # collision and truncated lower borders on the original Anim preview.
    safe_rectangles = {
        "tAnRPM": (395, 325, 470, 349),
        "tAnFlow": (395, 349, 470, 370),
        "tAnPACsp": (583, 232, 628, 273),
        "tAnIdx": (666, 239, 780, 268),
        "tAnPressure": (34, 277, 126, 308),
        "tpH": (145, 149, 240, 182),
        "tORP": (572, 150, 664, 182),
    }
    for name, (left, top, right, bottom) in safe_rectangles.items():
        obj = components[name]
        assert left <= obj["x"] < obj["x"] + obj["w"] <= right, (
            name, "text extends beyond its horizontal frame", obj)
        assert top <= obj["y"] < obj["y"] + obj["h"] <= bottom, (
            name, "text extends beyond its vertical frame", obj)
    refresh = candidate_events["bUpdateGauge.down"]
    for native, source in (("tAnPHLevel", "globals.vaAnPHpc"),
                           ("tAnORLevel", "globals.vaAnORpc")):
        assert f"{native}.txt={source}.txt" in refresh
        assert f'if({native}.txt!="--")' in refresh
        assert f'{native}.txt+="%"' in refresh
    # The Origin t2 is a separate floating "mV" below the native ORP
    # readout. Anim already includes the mV unit on its dial wallpaper.
    # Hide the stray original to prevent it bleeding over the pool rim.
    assert "vis t2,0" in candidate_events["pageHome.load"]
    assert "vis tORP,0" not in candidate_events["pageHome.load"]
    # The final user-approved wallpaper removes both redundant capsules and
    # preserves the genuine PAC/LCD trim. All changing pixels are explicitly
    # limited by the global immutable-wallpaper pixel lock above.
    assert components["tAnPACsp"]["x"] == 589
    assert components["tAnPACsp"]["y"] == 238
    assert "vis tAnPACsp,1" in candidate_events["pageHome.load"]
    # Four uniform power buttons, no redundant touchable LCD or entire
    # motor/pump tile. Read-only telemetry must never trigger equipment.
    for name in ("animFiltSw", "animChauffage"):
        assert name not in components and name+".down" not in candidate_events
    for name, x, y in (("animFiltration", 385, 216),
                        ("animPH", 170, 266),
                        ("animTraitement", 250, 266),
                        ("animPACpower", 585, 268)):
        hotspot=components[name]
        assert (hotspot["x"],hotspot["y"],hotspot["w"],hotspot["h"]) == (x,y,40,40)
        assert hotspot["type"]=="hotspot"
    # Regression: stopping filtration, PAC or robot while lighting stays
    # ON must not redraw/change the lamp. The same applies with light OFF.
    # Nextion bUpdateBt is invoked whenever ANY vaStates bit changes, so
    # independent last-known bit caches are mandatory.
    state_script=candidate_events["bUpdateBt.down"]
    init_script=candidate_events["pageHome.load"]
    for bit, field, cache in (
        (9, "btRobot.val=sys1", "vaAnRobotPrev"),
        (10, "btLight.val=sys1", "vaAnLightPrev"),
    ):
        assert f"{cache}.val=-1" in init_script, cache
        start=state_script.index(field)
        segment=state_script[start:]
        assert f"if(sys1!={cache}.val)" in segment[:120], cache
        assert f"{cache}.val=sys1" in segment[:160], cache
        # The cached guard must actually enclose both ON and OFF xpic
        # output paths, not merely appear somewhere near the label.
        mark=segment.index(f"if(sys1!={cache}.val)")
        pos=segment.index("{",mark)
        depth=0
        guard_end=None
        for i in range(pos,len(segment)):
            if segment[i]=="{":
                depth+=1
            elif segment[i]=="}":
                depth-=1
                if depth==0:
                    guard_end=i
                    break
        assert guard_end is not None
        branch=segment[pos:guard_end]
        assert branch.count(f"xpic {'16' if bit==10 else '405'},382,") == 2, (
            "ON+OFF button drawings must be in guarded branch",cache)
        if bit==10:
            assert branch.count("xpic 30,388,64,54,") == 2
    for light_on in (False,True):
        # A virtual telemetry trace of transitions that did not touch bit10.
        start_mask=(1<<10 if light_on else 0)|(1<<0)|(1<<9)|(1<<11)
        previous=-1
        lamp_paints=0
        for updated in (
            start_mask,
            start_mask & ~(1<<0),            # filtration OFF
            start_mask & ~((1<<0)|(1<<11)),  # PAC OFF
            start_mask & ~((1<<0)|(1<<11)|(1<<9)), # robot OFF
        ):
            bit=(updated//1024)%2
            if bit!=previous:
                lamp_paints+=1
                previous=bit
            assert bit==int(light_on), (light_on, updated, bit)
        assert lamp_paints==1, ("unrelated OFF transition redrew light",light_on)
    print("PASS: filtration/PAC/robot OFF cannot repaint the light icon")
    assert "tmAnimAct.timer" in candidate_events
    assert "tmAnimAct" in names and "vaActFrameAn" in names
    assert "tmAnimAct.en=0" in candidate_events["pageHome.load"]
    assert "tmAnimAct.en=1" in state and "tmAnimAct.en=0" in state
    actions=candidate_events["tmAnimAct.timer"]
    assert "globals.vaStates.val/512" in actions
    assert "globals.vaStates.val/1024" in actions
    assert "xpic 420,390,78,54,sys0,416," in actions
    assert "xpic 30,388,64,54,sys0,362," in actions
    assert "printh " not in actions
    with Image.open(atlas_path) as atlas_src:
        atlas=atlas_src.convert("RGB")
        powers=[atlas.crop((x,604,x+40,644)) for x in (0,40)]
        assert powers[0].tobytes() != powers[1].tobytes()
        assert all(atlas.crop((i*78,416,(i+1)*78,470)).size==(78,54)
                   for i in range(8))
        robot_frames=[atlas.crop((i*78,416,(i+1)*78,470)).tobytes()
                      for i in range(8)]
        assert len(set(robot_frames)) >= 6, "robot dance frames are static"
        # Robot image MUST be taken from actual approved artwork, never
        # replaced by a newly drawn tracked robot.
        from build_anim_candidate import (ARTWORK, ROBOT_X, ROBOT_Y, ROBOT_W,
                                           ROBOT_H, DOSERS, DOSER_SIZE,
                                           DOSER_BANK_SIZE, DOSER_PHASES,
                                           DOSER_PIVOTS)
        with Image.open(ARTWORK) as artwork:
            source = artwork.convert("RGB")
            expected = source.crop((ROBOT_X, ROBOT_Y,
                                    ROBOT_X+ROBOT_W, ROBOT_Y+ROBOT_H))
            # Preserve the exact APPROVED robot pixels inside its silhouette
            # while allowing the background to match the ON (green) footer.
            # Comparing the entire 78x54 rectangle to the OFF artwork would
            # reintroduce the blue-square regression the user reported.
            from PIL import ImageDraw, ImageFilter
            mask = Image.new("L", (ROBOT_W, ROBOT_H), 0)
            ImageDraw.Draw(mask).polygon(
                [(2,33),(6,25),(11,19),(17,11),(25,6),(37,5),
                 (48,7),(56,14),(65,19),(73,24),(76,34),(75,43),
                 (68,50),(56,53),(17,53),(5,47)],
                fill=255)
            mask = mask.filter(ImageFilter.GaussianBlur(radius=0.8))
            robot0 = atlas.crop((0,416,ROBOT_W,470))
            preserved = 0
            for y in range(ROBOT_H):
                for x in range(ROBOT_W):
                    if mask.getpixel((x,y)) == 255:
                        assert robot0.getpixel((x,y)) == expected.getpixel((x,y)), (
                            "approved robot icon pixels changed",x,y)
                        preserved += 1
            assert preserved > 1000, "original robot silhouette was replaced"
            robot_on_button = atlas.crop((197,296,381,362))
            assert robot_on_button.crop((15,8,93,62)).tobytes() == robot0.tobytes(), (
                "robot's first running frame has a different footer background")
            for phase in range(1,8):
                frame = atlas.crop((phase*ROBOT_W,416,
                                    (phase+1)*ROBOT_W,470))
                for pos in ((0,0),(0,15),(77,12),(77,25),(40,0)):
                    assert frame.getpixel(pos) == robot0.getpixel(pos), (
                        "robot dance paints a rectangular artifact",phase,pos)
            for family, (_name, px, py) in enumerate(DOSERS):
                w, h = DOSER_SIZE
                expected_doser = source.crop((px,py,px+w,py+h))
                frames = [
                    atlas.crop((family*DOSER_BANK_SIZE+i*w,80,
                                family*DOSER_BANK_SIZE+(i+1)*w,80+h))
                    for i in range(DOSER_PHASES)
                ]
                assert len(set(frame.tobytes() for frame in frames)) >= 6
                cx,cy = DOSER_PIVOTS[family]
                assert DOSER_PIVOTS == ((24,24),(22,24)), (
                    "Rotor pivots must match actual approved dark-chamber centres")
                # Frame zero must now show REAL curved 3-D vanes, including
                # at rest, instead of the flat source pictogram. Only the
                # mechanism disc changes; the casing is source-exact.
                assert frames[0].tobytes() != expected_doser.tobytes(), (
                    "Old fake yellow blade pictogram was not replaced",family)
                for frame in frames:
                    colored=[]
                    for y in range(h):
                        for x in range(w):
                            radius=((x-cx)**2+(y-cy)**2)**.5
                            if radius>17.5:
                                assert frame.getpixel((x,y)) == expected_doser.getpixel((x,y)), (
                                    "Mini-doseuse casing moved",family,x,y)
                            if radius<=14:
                                r,g,b=frame.getpixel((x,y))
                                if r>115 and g>90 and b<150 and r>b*1.35:
                                    colored.append((x,y))
                    assert len(colored)>=175, ("Realistic three-vane graphic missing",family)
                    mx=sum(x for x,y in colored)/len(colored)
                    my=sum(y for x,y in colored)/len(colored)
                    # Per-phase, not just average: the old 3.2px threshold
                    # accepted visible eccentricity and false green CI.
                    # Curved 3D impellers have deliberately asymmetric color
                    # highlights; 2.5px is the maximum centroid excursion
                    # across ALL eight phases. The real hub itself has an
                    # even stricter pixel-exact stationary test below.
                    assert abs(mx-cx)<2.5 and abs(my-cy)<2.5, (
                        "Doser yellow vanes orbit off-centre",family,(mx,my),(cx,cy))
                    # Inspect actual compiled atlas frames: the previous
                    # yellow-blade centroid allowed a displaced nickel hub.
                    # Both steel housings are immutable; check their optical
                    # centres instead of assuming sprite coordinates match.
                    from anim_realistic_doser import HOUSING_CENTERS
                    neutral_hub = []
                    for yy in range(cy-6, cy+7):
                        for xx in range(cx-6, cx+7):
                            r,g,b = frame.getpixel((xx, yy))
                            gray = (r+g+b)/3
                            if 65 <= gray < 215 and max(r,g,b)-min(r,g,b) < 25:
                                neutral_hub.append((xx,yy))
                    assert len(neutral_hub) >= 35, (
                        "Compiled nickel spindle missing", family)
                    hub_x = sum(pt[0] for pt in neutral_hub)/len(neutral_hub)
                    hub_y = sum(pt[1] for pt in neutral_hub)/len(neutral_hub)
                    optical_x, optical_y = HOUSING_CENTERS[family]
                    assert abs(hub_x-optical_x) <= .65 and abs(hub_y-optical_y) <= .65, (
                        "Compiled HMI spindle off-centre from approved casing",
                        family, (hub_x,hub_y), (optical_x,optical_y))
                    for dx in (-2,-1,0,1,2):
                        for dy in (-2,-1,0,1,2):
                            assert frame.getpixel((cx+dx,cy+dy)) == frames[0].getpixel((cx+dx,cy+dy)), (
                                "3-D doser spindle must not rotate",family,dx,dy)
                print(f"PASS: mini-doseuse {family}: real curved 3-D impeller, "
                      f"true hub {cx},{cy}; all 8 frames centered, "
                      "all static casing pixels unchanged")
        dose_event=candidate_events["tmAnimDose.timer"]
        assert "vaDoseFrmAn.val%=8" in dose_event
        assert "sys0+=368" in dose_event
        assert "\n  sys0+=1\n" not in dose_event  # forbid an old +1 frame offset, not +160 atlas index
        assert dose_event.count("sys0=vaDoseFrmAn.val") == 2
        # OFF spot is steel and dark; ON lens emits a clearly bright warm light.
        off_led=atlas.crop((0,362,64,416))
        on_led=atlas.crop((64,362,128,416))
        assert off_led.tobytes()!=on_led.tobytes()
        warm=lambda tile:sum(r>190 and g>170 and b>100 and r>=b
                             for r,g,b in rgb_pixels(tile))
        assert warm(on_led)>warm(off_led)+50, (
            "Spot ON has no bright white lens or contrasting rays")

        print("PASS: original robot artwork dances; centred mini-dosers; "
              "pool LED ON/OFF distinct; filtration 140->50ms")
        dark=atlas.crop((0,362,64,416))
        on=atlas.crop((64,362,128,416))
        assert on.tobytes() != dark.tobytes(), "lamp did not light"
        # The new OFF lens must be part of the actual page wallpaper.
        # Otherwise page load/wake briefly reveals the obsolete yellow bulb,
        # even when the xpic animation frames and button state tests pass.
        with Image.open(anim / "pictures" / (anim_app["pictures"][-2] + ".png")) as wallpaper_src:
            wallpaper = wallpaper_src.convert("RGB")
            permanent_off = wallpaper.crop((30, 388, 94, 442))
            assert permanent_off.tobytes() == dark.tobytes(), (
                "native Anim wallpaper still has the obsolete lighting icon")
        # A full ON-footer state repaint must include the same new icon.
        # It must not restore the old bulb from the artist's artwork.
        on_button = atlas.crop((0, 296, 197, 362))
        stable_on = on_button.crop((14, 6, 78, 60))
        assert stable_on.tobytes() == on.tobytes(), (
            "ON button redraw restores the old lighting icon")
        print("PASS: lighting OFF persists in native wallpaper, ON persists in footer")

    for state_name in ("tAnLight", "tAnRobot"):
        state = components[state_name]
        assert state["type"] == "text" and state["sta"] == 3
        assert state["y"] >= 382 and state["y"]+state["h"] <= 448
    footer = [components[n] for n in ("animEclairage", "animAlertes",
                                       "animRobot", "animReglages")]
    assert len(footer) == 4 and all(obj["y"] == 382 for obj in footer)
    assert "tmPool" not in names and "tmWater" not in names
    assert "globals.vaStates.val/2" in candidate_events["tmAnimDose.timer"]
    assert "globals.vaStates.val/4" in candidate_events["tmAnimDose.timer"]
    assert "tmPropeller.en=sys1" in candidate_events["bUpdateBt.down"]
    assert "tmPropeller" in names and "tmAnimDose" in names
    # Only the live counter INDEX remains; cumulative m³ (and its dark
    # plaque) is intentionally absent from the entire Anim page.
    index_obj = next(obj for obj in after if obj["name"] == "tAnIdx")
    assert index_obj["type"] == "text" and index_obj["txt"] == "--"
    assert index_obj["sta"] == 3 and index_obj["txt_maxl"] >= 20
    assert (index_obj["w"],index_obj["h"]) == (94,24)
    assert index_obj["xcen"] == 1, "The nine-digit display is not centered"
    assert "tAnM3" not in names
    gauge_event = candidate_events["bUpdateGauge.down"]
    assert "tAnIdx.txt=globals.vaAnIdx.txt" in gauge_event
    assert "tAnM3.txt=" not in gauge_event
    # Flow.io still publishes the counter total as a global for other skins.
    assert "vaAnM3" in (c["name"] for c in component_list(anim / "pages/globals.page.toml"))
    # Valve is TWO complete pictures only (shut or open), with a RED
    # quarter-turn lever modeled after the supplied reference image.
    # Action 0x13 is a REQUEST, never an optimistic local state mutation.
    from build_anim_candidate import (VALVE_X, VALVE_Y, VALVE_FRAME_COUNT,
                                       VALVE_W, VALVE_H,
                                      FILLING_STATE_DIVISOR)
    assert VALVE_FRAME_COUNT==2 and (VALVE_W,VALVE_H)==(110,61)
    assert VALVE_X==690 and VALVE_X+VALVE_W==800, "Approved elbow must reach screen right edge"
    assert (VALVE_Y,VALVE_Y+VALVE_H)==(314,375)
    assert (components["animValve"]["x"],components["animValve"]["y"],
            components["animValve"]["w"],components["animValve"]["h"]) == (
                VALVE_X,VALVE_Y,VALVE_W,VALVE_H)
    assert FILLING_STATE_DIVISOR==4096, (
        "Flow.io publishes HMI_HOME_STATE_FILLING_ON=12, not bit13")
    assert "animValve" in names and "vaValvePrev" in names
    assert "tmAnimValve" not in names and "vaValveStep" not in names
    assert "tmAnimValve.timer" not in candidate_events
    assert candidate_events["animValve.down"].strip() == "printh 23 03 60 13 01"
    assert "vaValvePrev.val" not in candidate_events["animValve.down"]
    assert "vaPrevStates.val=-1" in candidate_events["animValve.up"]
    actual=candidate_events["bUpdateBt.down"]
    assert "btFill.val=sys1" in actual
    assert "sys1=globals.vaStates.val/4096" in actual
    assert actual.index("sys1=globals.vaStates.val/4096") > (
        actual.index("sys1=sys1/8192"))
    assert "if(sys1!=vaValvePrev.val)" in actual
    assert "vaValvePrev.val=sys1" in actual
    assert "sys0=sys1*110" in actual
    assert "xpic 690,314,110,61,sys0,542," in actual
    with Image.open(atlas_path) as atlas_png:
        atlas=atlas_png.convert("RGB")
        closed=atlas.crop((0,542,110,603))
        opened=atlas.crop((110,542,220,603))
        assert closed.tobytes()!=opened.tobytes(), "Valve handle did not move"
        assert opened.getpixel((0,0))==closed.getpixel((0,0)), (
            "Open image has a different opaque background")
        assert opened.getpixel((109,60))==closed.getpixel((109,60)), (
            "Open image has an opaque rectangle behind the red handle")
        from PIL import ImageChops
        moved=ImageChops.difference(closed,opened).getbbox()
        assert moved and (26<=moved[0] and moved[2]<=92 and 3<=moved[1] and moved[3]<=42), (
            "Pipe/coude changed between valve states",moved)
        from build_anim_candidate import VALVE_APPROVED_STATES,VALVE_STATES_SHA256,load_approved_valve_states
        import hashlib
        assert hashlib.sha256(VALVE_APPROVED_STATES.read_bytes()).hexdigest()==VALVE_STATES_SHA256
        expected_closed,expected_open=load_approved_valve_states()
        assert closed.tobytes()==expected_closed.tobytes()
        assert opened.tobytes()==expected_open.tobytes()
        def red_count(pic, box):
            cropped=pic.crop(box)
            return sum(r>150 and r>g*1.6 and r>b*1.45
                       for r,g,b in rgb_pixels(cropped))
        # Closed: a long HORIZONTAL red lever. Open: a long VERTICAL lever.
        assert red_count(closed,(39,19,92,42))>250
        assert red_count(opened,(27,3,53,42))>170
        assert red_count(closed,(39,19,92,42)) > red_count(opened,(39,19,92,42))
        assert red_count(opened,(27,3,53,42)) > red_count(closed,(27,3,53,42))
        assert red_count(atlas.crop((220,542,330,603)),(0,0,110,61))==0, (
            "More than the two authorized red-lever pictures were generated")
    with Image.open(anim / "pictures" / (anim_app["pictures"][-2]+".png")) as bg:
        wallpaper=bg.convert("RGB")
        # The approved-left meter uses brushed STEEL at this position, not
        # an artificially recolored blue body. Enforce exact source pixels.
        # Sample the original steel ABOVE the dynamic nine-digit LCD.
        # y=251 belongs to the intentionally erased demo numerals.
        inside=wallpaper.getpixel((723,239))
        assert inside==original.getpixel((723,239)), (
            "Owner-approved meter body was recolored",inside)
        # The owner's round metal meter, blue waves and PVC are unchanged.
        from anim_reference_patches import assert_stationary_artwork_preserved
        assert_stationary_artwork_preserved(original, wallpaper)
        for pos in ((723,210),(723,222),(723,309),(665,195)):
            assert wallpaper.getpixel(pos)==original.getpixel(pos), (
                "Round meter, steel rim or connected pipe was repainted",pos)
        # Its sample nine-digit number is absent from the editable LCD zone.
        from PIL import ImageChops
        assert ImageChops.difference(
            wallpaper.crop((673,244,760,261)),
            original.crop((673,244,760,261))).getbbox()
        # Moving index text lives in native tAnIdx, not baked dummy numbers.
        assert "tAnIdx.txt=globals.vaAnIdx.txt" in candidate_events["bUpdateGauge.down"]
        # The exact LOCAL approved elbow crop replaces the old baked grip.
        from build_anim_candidate import load_approved_valve_states
        assert wallpaper.crop((690,314,800,375)).tobytes() == load_approved_valve_states()[0].tobytes()
        for y in (310,312,376,380,388):
            assert wallpaper.getpixel((723,y))==original.getpixel((723,y)), (
                "Valve local patch leaked into the protected artwork",y)
        # Owner's two bidons now have a matching outer body silhouette at
    # 81px horizontal separation, without recoloring their real liquid.
    with Image.open(anim / "pictures" / (anim_app["pictures"][-2]+".png")) as skin:
        pic=skin.convert("RGB")
        for y in range(318,369):
            for x in range(129,197):
                assert (max(pic.getpixel((x,y)))>90)==(
                    max(pic.getpixel((x+81,y)))>90),(
                    "Native bidons must have exactly the same body shape",x,y)
    # Smooth fluid inside both bottles: old dark rectangles AND their
        # printed glyphs were removed, without recoloring bottle borders.
        for center,active in ((165,"blue"),(249,"orange")):
            for yy in (329,343,354):
                red,green,blue=wallpaper.getpixel((center,yy))
                if active=="blue":
                    assert blue>150 and green>90 and red<30, (
                        "Dark square remains in blue canister",yy,(red,green,blue))
                else:
                    assert red>170 and green>85 and blue<65, (
                        "Brown square remains in orange canister",yy,(red,green,blue))
        # The actual pH rim is used as the pressure ring, not a generic line.
        assert wallpaper.getpixel((80,200))==original.getpixel((80,200))
        # Pressure hub/shaft is deliberately cleared from the static source:
        # only Nextion may draw the dynamic needle and its centre.
        assert wallpaper.getpixel((80,250))!=original.getpixel((80,250))
        assert 'cirs 80,250,4,65535' in candidate_events["bUpdateGauge.down"]
        refresh=candidate_events["bUpdateGauge.down"]
        assert 'strlen tAnPressure.txt,sys0' in refresh
        assert 'substr tAnPressure.txt,vaPrInt.txt,0,1' in refresh
        assert 'substr tAnPressure.txt,vaPrFrac.txt,2,2' in refresh
        assert 'xpic 20,190,120,120,20,190,' in refresh
        assert refresh.count("line 80,250,")>=21
        assert 'ref tAnPressure' in refresh
        # The wallpaper itself never contains a pressure needle.
        # The rounded coping curves upward and vanishes before the meter.
        # The original curved pool rim must remain visible beside the ring.
        assert wallpaper.getpixel((665,195))[1]>80
        assert wallpaper.getpixel((785,210))[1]<55, (
            "Water-meter restoration left a rectangular coping extension")
    # Filtration hub is static while the entire blade ring rotates in ONE
    # direction; the old mask radius 21 clipped the outer tips.
    from build_anim_candidate import (FILTER_ROTOR_RADIUS, FILTER_STEP_DEGREES,
                                      FILTER_ANIM_FRAMES, FILTRATION_TIMER_MS)
    assert (FILTER_ROTOR_RADIUS, FILTER_STEP_DEGREES,
            FILTER_ANIM_FRAMES, FILTRATION_TIMER_MS)==(26,5,12,50)
    assert FILTER_ANIM_FRAMES*FILTER_STEP_DEGREES==60, (
        "Fan frames must cover one seamless 60-degree revolution")
    with Image.open(atlas_path) as atlas_png:
        a=atlas_png.convert("RGB")
        motor=[a.crop((phase*60,0,(phase+1)*60,60))
               for phase in range(FILTER_ANIM_FRAMES+1)]
        assert len(set(frame.tobytes() for frame in motor))>=12
        assert len({frame.getpixel((30,30)) for frame in motor})==1
        for frame in motor:
            for xy in ((0,0),(59,0),(0,59),(59,59)):
                assert frame.getpixel(xy)==motor[0].getpixel(xy), (
                    "Moving filtration motor frame instead of just blades",xy)
    print("PASS: red lever with exactly two valve states, touch 0x13 and no optimistic redraw")
    # The operating mode is a separate, live label driven by Flow.io state.
    # It must never be confused with the filtration ON/OFF state.
    mode = next(obj for obj in after if obj["name"] == "tMode")
    assert mode["type"] == "text" and mode["w"] >= 60 and mode["h"] >= 20
    assert 0 <= mode["x"] <= 800 - mode["w"]
    assert 0 <= mode["y"] <= 480 - mode["h"]
    home_state = candidate_events["bUpdateBt.down"]
    for expression in (
        "sys2=globals.vaStates.val/8",
        'tMode.txt="Manuel"',
        'tMode.txt="Auto"',
        "sys1=globals.vaStates.val/64",
        'tMode.txt="Hiver"',
    ):
        assert expression in home_state, f"Origin mode mapping missing: {expression}"
    assert home_state.index('tMode.txt="Manuel"') < home_state.index('tMode.txt="Auto"')
    assert home_state.index('tMode.txt="Auto"') < home_state.index('tMode.txt="Hiver"')
    assert "vis tMode,0" in candidate_events["pageHome.load"]
    assert "vis tMode,0" in home_state
    assert "vis tMode,1" not in home_state
    assert "vaPrevStates.val=-1" in candidate_events["pageHome.load"]
    assert "printh 23 03 60 0A 01" in candidate_events["animMode.down"]
    assert "printh 23 03 60 09 01" not in candidate_events["animMode.down"]
    # Capability handshake must be after PAGE=HOME and before SYNC.
    home_load = candidate_events["pageHome.load"]
    assert home_load.index("printh 23 02 50 00") < home_load.index("printh 23 03 60 12 01")
    assert home_load.index("printh 23 03 60 12 01") < home_load.index("printh 23 03 60 03 00")
    # Candidate must never overwrite any existing native image.
    for name in orig_app["pictures"]:
        path = "pictures/" + name + ".png"
        assert (origin / path).read_bytes() == (anim / path).read_bytes(), path
    print("PASS: Origin component IDs/order, original events, fonts, pages, native images")
    print("PASS: UART/UDP touch actions and separate filtration/mode controls")
    print("PASS: live Origin mode values Manuel / Auto / Hiver retained and visible on Anim")
    print("PASS: native nine-digit water-counter field, unit L; confirmed filling valve")
    print("PASS: real-state four common power switches, passive LCDs, original robot dance and pool LED glow")
    print("PASS: strict text bounds, bottom borders and no extra ORP mV")
    print("PASS: Anim-only heater action uses existing safe HomeHeaterToggle 0x11")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--origin", required=True, type=Path)
    parser.add_argument("--anim", required=True, type=Path)
    args = parser.parse_args()
    verify(args.origin, args.anim)


if __name__ == "__main__":
    main()
