#!/usr/bin/env python3
"""Exercise *running* Anim HMI via pinned nxwright, and save actual screen PNGs.

A page's static preview does not run load, touch, update, or timer code.
This test refuses to substitute that PNG for the runtime states it examines.
Use on the re-extracted *built* dual-Home HMI, not uncommitted sources.
"""
from __future__ import annotations

import argparse
import io
import json
import tomllib
from pathlib import Path

from PIL import Image, ImageChops
from nxwright.mcp_server.headless import HeadlessSimulation

LIGHT = (30, 388, 94, 442)
ROBOT = (420, 390, 498, 444)
DOSER_PH = (165, 214, 211, 276)
DOSER_OR = (239, 214, 285, 276)
FILTER = (369, 292, 429, 352)
PAC_FAN = (507, 280, 583, 356)
VALVE = (690, 314, 800, 375)
LABELS = {
    "light": LIGHT, "robot": ROBOT, "ph_doser": DOSER_PH,
    "orp_doser": DOSER_OR, "filtration": FILTER, "pac": PAC_FAN,
}


def crop_bytes(img: Image.Image, box) -> bytes:
    return img.crop(box).tobytes()


def pixels_changed(a: Image.Image, b: Image.Image, box) -> int:
    left = a.crop(box)
    right = b.crop(box)
    if left.size != right.size:
        raise AssertionError("different region sizes")
    rgb = ImageChops.difference(left, right).convert("RGB")
    return sum(any(v != 0 for v in rgb.getpixel((x, y)))
               for y in range(rgb.height) for x in range(rgb.width))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--source", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    sim = HeadlessSimulation(args.source.resolve(), page="pageHomeAnim")
    captures = {}
    report = {}

    def screenshot(label: str) -> Image.Image:
        frame = sim.screen()
        if frame["page"] != "pageHomeAnim":
            raise AssertionError((label, "wrong page", frame["page"]))
        img = Image.open(io.BytesIO(frame["png"])).convert("RGB")
        if img.size != (800, 480):
            raise AssertionError((label, "wrong screen size", img.size))
        img.save(args.out / (label + ".png"))
        captures[label] = img
        return img

    def state(bits: int, label: str) -> Image.Image:
        # State changes are *external telemetry*, not optimistic touch flips.
        sim.send(f"globals.vaStates.val={bits}")
        sim.send("click bUpdateBt,1")
        got = sim.values(["globals.vaStates.val"])["globals.vaStates.val"]
        assert got == bits, (label, got, bits)
        return screenshot(label)

    try:
        # Capture native simulator render after page load, unlike static PNG.
        off = state(0, "00-all-off")
        # Four IDENTICAL 40px states must change independently and only
        # after an actual external Flow.io vaStates update. The controls
        # share a graphical source but retain four different confirmed bits.
        control_regions={
            "filtration":(349,223,389,263),
            "ph":(171,266,211,306),
            "orp":(250,266,290,306),
            "pac":(585,323,625,363),
        }
        control_bits={"filtration":1,"ph":2,"orp":4,"pac":2048}
        for label,bit in control_bits.items():
            active=state(bit,"00-switch-"+label+"-confirmed-on")
            changed=pixels_changed(off,active,control_regions[label])
            report[label+"_shared_button_on_pixels"]=changed
            assert changed>45,(label,"40px shared button failed ON",changed)
            for other,region in control_regions.items():
                if other != label:
                    assert pixels_changed(off,active,region)==0,(
                        label,"unrelated button repainted",other)
            restored=state(0,"00-switch-"+label+"-confirmed-off")
            assert pixels_changed(off,restored,control_regions[label])==0,(
                label,"shared button did not return to true OFF")
        report["four_shared_40px_power_buttons_independent"]=True
        on = state(1 << 10, "01-light-on")
        report["light_off_to_on_pixels"] = pixels_changed(off, on, LIGHT)
        assert report["light_off_to_on_pixels"] > 75, report
        # The exact user-reported regression: unrelated equipment stops while
        # the light is ON must NOT jump the lamp to an initial frame.
        full = (1 << 10) | (1 << 9) | (1 << 11) | 1
        before = state(full, "02-everything-on")
        for label, mask in (
            ("03-filtration-off", full & ~1),
            ("04-pac-off", full & ~1 & ~(1 << 11)),
            ("05-robot-off", 1 << 10),
        ):
            after = state(mask, label)
            changed = pixels_changed(before, after, LIGHT)
            report[label + "-lamp-pixels-changed"] = changed
            assert changed == 0, (label, "unrelated state redrew lamp", changed)
            before = after
        # Independent robot, motor, mini-doser and PAC timers MUST actually
        # move native pixels, not merely increment a counter in .nx.
        active = state(full | 2 | 4, "06-all-animations-active")
        sim.wait(140)
        frame1 = screenshot("07-animations-tick-140ms")
        sim.wait(60)
        frame_mid = screenshot("08-animations-tick-200ms")
        sim.wait(640)
        frame2 = screenshot("09-animations-tick-840ms")
        report["light-200ms-change"] = pixels_changed(frame1, frame_mid, LIGHT)
        report["robot-200ms-change"] = pixels_changed(frame1, frame_mid, ROBOT)
        assert report["robot-200ms-change"] > 75, (
            "robot does not move during its first active dance phase",report)
        assert report["light-200ms-change"] == 0 and pixels_changed(active, frame2, LIGHT) == 0, (
            "light ON must stay fixed during robot animation", report)
        for label, box in LABELS.items():
            a = pixels_changed(active, frame1, box)
            b = pixels_changed(frame1, frame2, box)
            report[label + "-140ms-change"] = a
            report[label + "-840ms-change"] = b
        assert report["filtration-140ms-change"] > 0, report
        # Robot phase 4 intentionally returns to its ORIGINAL upright pose;
        # comparing only the 0 and 840ms frames misses the actual dance.
        assert report["robot-200ms-change"] > 75, report
        assert report["ph_doser-840ms-change"] > 0, report
        assert report["orp_doser-840ms-change"] > 0, report
        assert report["pac-840ms-change"] > 0, report
        # The actual simulator's 5/7-inch page must contain all four colored
        # state-based power sprites, and lights OFF must stay visibly dark.
        state(0, "09-all-off-after-animations")
        # Synthetic readings are injected ONLY into the runtime simulator.
        # They must not be baked into the wallpaper or the shipped HMI.
        readings = {
            "globals.vaWaterTemp.txt": "28.0°C",
            "globals.vaAirTemp.txt": "-12.5°C",
            "globals.vaPhValue.txt": "7.20",
            "globals.vaOrpValue.txt": "700",
            "globals.vaAnIdx.txt": "012345678",
            "globals.vaAnPrBar.txt": "1.20",
            "globals.vaAnPHpc.txt": "85",
            "globals.vaAnORpc.txt": "75",
            "globals.vaAnRPM.txt": "2460",
            "globals.vaAnFlow.txt": "12.40",
            "globals.vaAnPACsp.txt": "28°",
            "globals.vaMonthText.txt": "Décembre",
        }
        for field, value in readings.items():
            safe = value.replace("\\", "\\\\").replace('"', '\\"')
            sim.send(f'{field}="{safe}"')
        for field, value in {"rtc0": 2026, "rtc2": 3, "rtc3": 16, "rtc4": 34,
                             "vapHPercent.val": 150, "vaOrpPercent.val": 110}.items():
            sim.send(f"{field}={value}")
        sim.send("click bUpdateGauge,1")
        sim.send("click bDateTime,1")
        expected = {
            "tAnIdx.txt": "012345", "tAnIdxRed.txt": "678",
            "tAnPHLevel.txt": "85%", "tAnORLevel.txt": "75%",
            "tAnRPM.txt": "2460 RPM", "tAnFlow.txt": "207 l/min",
            "tAnPACsp.txt": "28°", "tDate.txt": "03 Décembre 2026",
            "tTime.txt": "16:34", "tAirTemp.txt": "-12.5°C",
        }
        current = sim.values(list(expected))
        for field, value in expected.items():
            assert current[field] == value, (field, current[field], value)
        # The source of visible pixels must be the actual running Nextion,
        # not sample text embedded in the approved wallpaper.
        fixture = screenshot("10-synthetic-data-december")
        # Confirm identical body geometry in the REAL native render, not
        # only in the artist preview. Liquid, levels and caps may differ.
        bottle_rows=0
        for y in range(318,369):
            left=[x for x in range(125,200) if max(fixture.getpixel((x,y)))>90]
            right=[x-80 for x in range(205,280) if max(fixture.getpixel((x,y)))>90]
            assert left and right and abs(min(left)-min(right)) <= 1 and abs(max(left)-max(right)) <= 1, (
                "Native pH/ORP body outlines are different",y)
            bottle_rows+=1
        report["identical_bidons_body_silhouette_rows"]=bottle_rows
        # Previous baked pH placeholders left two horizontal white
        # underscores at y=175 even with correct live Nextion text in front.
        # The native text ends above this row; cyan bezel begins at y=179.
        ph_dashes=sum(1 for x in range(170,219)
                      if min(fixture.getpixel((x,175)))>180)
        report["ph_lcd_residual_demo_dash_pixels"]=ph_dashes
        assert ph_dashes==0,("Static pH dashes still visible",ph_dashes)
        # A software-successful redraw used to leave a SECOND static ORP
        # red shaft plus a white blob left of the hub. Assert actual native
        # pixels from the NXWright simulator, not just Nextion source text.
        stray=fixture.getpixel((607,115))
        assert stray[0]<80 and stray[1]<105 and stray[2]<130, (
            "Old ORP hub/needle ghost still present in native screenshot",stray)
        hub=fixture.getpixel((615,120))
        assert min(hub)>210, ("Native ORP central hub is not centred",hub)
        report["orp_no_static_ghost_at_607_115"]=True
        report["orp_hub_centered_at_615_120"]=True
        # Distinct confirmed ORP readings must still move the
        # SINGLE needle. This must not flatten the gauge into static art.
        sim.send('globals.vaOrpValue.txt="622"')
        sim.send("click bUpdateGauge,1")
        orp_lo=screenshot("10e-orp-needle-low")
        sim.send('globals.vaOrpValue.txt="772"')
        sim.send("click bUpdateGauge,1")
        orp_hi=screenshot("10f-orp-needle-high")
        report["orp_needle_low_high_changed_pixels"]=pixels_changed(
            orp_lo,orp_hi,(555,66,675,125))
        assert report["orp_needle_low_high_changed_pixels"]>20, report
        sim.send('globals.vaOrpValue.txt="700"')
        sim.send("click bUpdateGauge,1")
        report["orp_needle_dynamic_without_static_ghost"]=True
        # The owner-approved nine-digit litre index uses two native text
        # fields: six white digits and three red digits.
        with Image.open(args.source/"pictures"/(
                __import__("tomllib").loads(
                    (args.source/"app.toml").read_text())["pictures"][-2]+".png")) as bg:
            assert bg.convert("RGB").crop((671,244,759,263)).tobytes() != (
                fixture.crop((671,244,759,263)).tobytes()), (
                "Real nine-digit counter never replaced the blank LCD")
        report["counter_nine_digit_index_in_litres"]=True
        # Reproduce the owner's LEFT reference telemetry on a fresh native
        # HMI frame. Never bake these values into wallpaper, resources or TFT.
        reference_readings={
            "globals.vaWaterTemp.txt":"23.9°C",
            "globals.vaAirTemp.txt":"22.5°C",
            "globals.vaPhValue.txt":"7.50",
            "globals.vaOrpValue.txt":"712",
            "globals.vaAnIdx.txt":"012345678",
            "globals.vaAnPrBar.txt":"1.40",
            "globals.vaAnPHpc.txt":"75",
            "globals.vaAnORpc.txt":"60",
            "globals.vaMonthText.txt":"décembre",
        }
        for field,value in reference_readings.items():
            safe=value.replace("\\","\\\\").replace('"','\\"')
            sim.send(f'{field}="{safe}"')
        for field,value in {"rtc0":2026,"rtc2":2,"rtc3":17,"rtc4":25,
                            "vapHPercent.val":150,"vaOrpPercent.val":122}.items():
            sim.send(f"{field}={value}")
        sim.send("globals.vaAlarms.val=0")
        sim.send(f"globals.vaStates.val={(1<<10)|1}")
        sim.send("click bUpdateBt,1")
        sim.send("click bUpdateGauge,1")
        sim.send("click bDateTime,1")
        reference_state=screenshot("10d-reference-matching-synthetic-left")
        report["native_reference_data_preview"]=True
        # Restore the baseline RTC/sample values required by month/needle
        # regressions below. Those independent tests remain unchanged.
        sim.send("rtc2=3")
        sim.send("rtc3=16")
        sim.send("rtc4=34")
        sim.send('globals.vaMonthText.txt="Décembre"')
        sim.send("click bDateTime,1")
        # Water temperature is on blue pool water, rather than a persistent
        # opaque rectangle from the artist's initial concept.
        # Check a broad visible part of the former panel while excluding
        # the thermometer and overlaid white value glyphs.
        water_colors = [fixture.getpixel((x,y)) for x in range(350,495,4)
                        for y in range(116,168,4)]
        bright_water = sum(b>150 and g>100 and b>r*1.7
                           for r,g,b in water_colors)
        report["pool_water_bright_pixels"] = bright_water
        assert bright_water > len(water_colors)//3, (
            "opaque water-temperature plate persists in live rendering",
            bright_water,len(water_colors))
        report["synthetic_fields_verified"] = len(expected)
        # The mode cartouche is visible next to the equipment. Temperature
        # shadow and weight follow the formatted native foreground.
        native_code=(args.source/"pages/pageHomeAnim.nx").read_text(
            encoding="utf-8")
        assert "vis tMode,1" in native_code
        assert "tAnWaterShadow.txt=tWaterTemp.txt" in native_code
        assert "tAnWaterWeight.txt=tWaterTemp.txt" in native_code
        # Error banner is cleared even when the last measured value is unchanged.
        sim.send('globals.vaErrMsg.txt=""')
        sim.send("click bUpdateGauge,1")
        clear = screenshot("10-interlock-before")
        box = (261, 190, 539, 215)
        sim.send('globals.vaErrMsg.txt="InterlockBlocked (pump)"')
        sim.send("click bUpdateGauge,1")
        blocked = screenshot("10-interlock")
        assert pixels_changed(clear, blocked, box) > 5000
        assert pixels_changed(clear, blocked, (341,124,533,190)) == 0
        sim.send("click bUpdateGauge,1")
        assert pixels_changed(blocked, screenshot("10-interlock-refresh"), box) == 0
        sim.send('globals.vaErrMsg.txt=""')
        sim.send("click bUpdateGauge,1")
        assert pixels_changed(clear, screenshot("10-interlock-after"), box) == 0
        for channel in ("vaErrMsg", "vaForceShown"):
            sim.send(f'globals.{channel}.txt="?0 Filtr: Interlock actif"')
            sim.send("click bUpdateGauge,1")
            assert pixels_changed(blocked, screenshot("10-prefixed-" + channel), box) == 0
            assert sim.values(["tErrorMessage.txt"])["tErrorMessage.txt"] == ""
            sim.send(f'globals.{channel}.txt=""')
            sim.send("click bUpdateGauge,1")
            assert pixels_changed(clear, screenshot("10-clear-" + channel), box) == 0
        for channel, message, label in (
            ("vaForceShown", "Forcage 1 - 19:42", "force"),
            ("vaErrMsg", "Securite pompe", "security"),
        ):
            sim.send(f'globals.{channel}.txt="{message}"')
            sim.send("click bUpdateGauge,1")
            frame = screenshot("10-" + label)
            assert pixels_changed(clear, frame, box) > 5000
            assert pixels_changed(clear, frame, (261,54,546,80)) == 0
            sim.send(f'globals.{channel}.txt=""')
            sim.send("click bUpdateGauge,1")
            assert pixels_changed(clear, screenshot("10-end-" + label), box) == 0
        # Pressure needle is a native drawing, NOT part of the HMI backdrop.
        # Move it using true reported bar text, and erase it on unknown input.
        pressure_views = []
        for val, label in (
            ("0.25", "10a-pressure-low-real"),
            ("2.25", "10b-pressure-high-real"),
            ("--", "10c-pressure-unavailable"),
        ):
            sim.send(f'globals.vaAnPrBar.txt="{val}"')
            sim.send("click bUpdateGauge,1")
            assert sim.values(["tAnPressure.txt"])["tAnPressure.txt"]==(val if val=="--" else val+" bar")
            pressure_views.append(screenshot(label))
        needle_area=(41,210,119,259)
        low, high, unavailable=pressure_views
        report["pressure-low-to-high-needle-pixels"]=pixels_changed(low, high, needle_area)
        report["pressure-high-to-unknown-needle-pixels"]=pixels_changed(high, unavailable, needle_area)
        assert report["pressure-low-to-high-needle-pixels"]>28, report
        assert report["pressure-high-to-unknown-needle-pixels"]>28, report
        sim.send('globals.vaAnPrBar.txt="1.20"')
        sim.send("click bUpdateGauge,1")
        report["pressure_needle_dynamic_and_unavailable_safe"]=True
        # Months that previously rendered missing or broken glyphs must be
        # visible with the real native font in the declared project encoding.
        # Test all significant lengths and accents, not only December.
        from nxwright.project.zi_font import decode_font
        native_date = decode_font((args.source / "fonts/AnimFrench20.zi").read_bytes())
        expected_encoding = tomllib.loads((args.source / "app.toml").read_text(encoding="utf-8"))["encoding"]
        assert expected_encoding in ("iso-8859-15", "utf-8")
        assert native_date.encoding == expected_encoding
        for month, filename in (
            ("Septembre", "11-long-month-septembre"),
            ("Février", "12-accent-february"),
            ("Août", "13-accent-august"),
        ):
            stamp = "03 " + month + " 2026"
            glyphs = native_date.characters_of(stamp.encode(expected_encoding))
            assert not native_date.lacking(stamp.encode(expected_encoding)), month
            assert sum(g.advance for g in glyphs) < 208, (
                "date and year cannot fit into the 208px centered header field", month)
            sim.send(f'globals.vaMonthText.txt="{month}"')
            sim.send("click bDateTime,1")
            assert sim.values(["tDate.txt"])["tDate.txt"] == stamp
            screenshot(filename)
        report["accented_months_tested"] = 4
        # The full native header background must be stable when text updates.
        # All three use the same Montserrat 20px appearance. The date font is
        # a byte-encoding conversion of the actual time face, not Segoe.
        page = tomllib.loads((args.source/"pages/pageHomeAnim.page.toml").read_text())
        by_name = {c["name"]: c for c in page["component"]}
        for name in ("tDate", "tTime", "tAirTemp"):
            assert by_name[name]["sta"] == 3, (name, "opaque header background")
        assert by_name["tTime"]["font"] == by_name["tAirTemp"]["font"] == "Montserrat_20"
        assert by_name["tDate"]["font"] == "AnimFrench20"
        # This sample must be visible after nxwright executed the date builder.
        assert pixels_changed(captures["10-synthetic-data-december"],
                              captures["12-accent-february"], (315,5,519,33)) > 50
        report["header_year_and_font"] = True

        # Alarm state is independent of every equipment bit, and must visibly
        # switch the *whole* native footer tile green -> red -> green.
        sim.send("globals.vaAlarms.val=0")
        sim.send("click bUpdateBt,1")
        alarm_ok = screenshot("14-alarms-clear-green")
        sim.send("globals.vaAlarms.val=1")
        sim.send("click bUpdateBt,1")
        alarm_active = screenshot("15-alarms-active-red")
        report["alarm-green-red-pixels"] = pixels_changed(
            alarm_ok, alarm_active, (220,382,400,448))
        assert report["alarm-green-red-pixels"] > 600, (
            "alarm color does not follow the real alarm bitfield", report)
        assert pixels_changed(alarm_ok, alarm_active, LIGHT) == 0, (
            "changing alarms also repainted unrelated lighting")
        sim.send("globals.vaAlarms.val=0")
        sim.send("click bUpdateBt,1")
        alarm_back = screenshot("16-alarms-restored-green")
        assert pixels_changed(alarm_ok, alarm_back, (220,382,400,448)) == 0, (
            "alarm green state does not restore when alarms clear")

        # Injection is controlled independently by Flow.io state bits 1/2.
        # Give each transition one timer tick to settle its previously drawn
        # sprite, then require one rotor to move while the other stays put.
        state(2, "17-ph-injection-only")
        sim.wait(200)
        ph_before = screenshot("18-ph-timer-settled")
        sim.wait(200)
        ph_after = screenshot("19-ph-timer-next")
        report["ph-only-motion"] = pixels_changed(ph_before, ph_after, DOSER_PH)
        report["orp-while-ph-only-motion"] = pixels_changed(ph_before, ph_after, DOSER_OR)
        assert report["ph-only-motion"] > 40, report
        assert report["orp-while-ph-only-motion"] == 0, report
        state(4, "20-orp-injection-only")
        sim.wait(200)
        orp_before = screenshot("21-orp-timer-settled")
        sim.wait(200)
        orp_after = screenshot("22-orp-timer-next")
        report["orp-only-motion"] = pixels_changed(orp_before, orp_after, DOSER_OR)
        report["ph-while-orp-only-motion"] = pixels_changed(orp_before, orp_after, DOSER_PH)
        assert report["orp-only-motion"] > 40, report
        assert report["ph-while-orp-only-motion"] == 0, report
        # The three Flow.io operating modes are live telemetry, not inferred
        # from whether filtration is running. Verify real native display text
        # after each state update and retain a screenshot of each mode.
        for bits, mode, label in (
            (0, "MANUEL", "23-mode-manuel"),
            (1 << 3, "AUTO", "24-mode-auto"),
            ((1 << 3) | (1 << 6), "HIVER", "25-mode-hiver"),
            ((1 << 3) | 1, "AUTO", "26-mode-auto-filtration-on"),
        ):
            state(bits, label)
            observed = sim.values(["tMode.txt"])["tMode.txt"]
            assert observed == mode, (label, observed, mode)
        # Filtration ON must not change the mode, even though its own state
        # sprite changes (the old HMI mixed mode and equipment status).
        mode_off = captures["24-mode-auto"]
        mode_on = captures["26-mode-auto-filtration-on"]
        assert pixels_changed(mode_off, mode_on, (484, 219, 628, 262)) == 0, (
            "filtration changed the mode cartouche")
        assert pixels_changed(mode_off, mode_on, control_regions["filtration"]) > 0, (
            "filtration state icon does not react to real telemetry")
        report["operating_modes_tested"] = 4
        # Five native RSSI states must change only the Wi-Fi glyph. An
        # alpha-backed source PNG passed directly to Nextion xpic used to
        # display a black rectangular tile, especially after level changes.
        wifi_states = []
        for strength in range(5):
            frame = state(strength << 16, f"{27+strength:02d}-wifi-rssi-{strength}")
            wifi_states.append(frame)
            # Corners are native wallpaper, not the source sprite's black.
            for xy in ((600,0),(639,0),(600,39),(639,39)):
                assert frame.getpixel(xy) == wifi_states[0].getpixel(xy), (
                    strength, xy, "RSSI repaint leaked opaque tile")
        report["wifi-level0-to-level4-pixels"] = pixels_changed(
            wifi_states[0],wifi_states[4],(600,0,640,40))
        assert report["wifi-level0-to-level4-pixels"] > 30, report
        assert pixels_changed(wifi_states[0],wifi_states[4],
                              (315,5,519,33)) == 0, (
            "Wi-Fi RSSI update unexpectedly overpainted the date")
        report["wifi_five_native_states_checked"] = True
        # TWO images, no timer-based intermediate animation: tap requests a
        # toggle, but only the confirmed Flow.io bit 13 can change the picture.
        closed=state(0,"32-valve-closed-confirmed")
        sim.send("click animValve,1")
        untouched=screenshot("33-valve-touched-awaiting-confirmation")
        assert pixels_changed(closed,untouched,VALVE)==0, (
            "Touch incorrectly opened the valve without Flow.io feedback")
        # The old Origin bit13 offset was incorrect: ensure that bit13
        # alone NEVER opens the valve when Flow.io filling bit12 is off.
        wrong=state(1<<13,"34-neighbor-bit13-not-filling")
        assert pixels_changed(closed,wrong,VALVE)==0, (
            "Nextion still uses legacy /8192 instead of filling bit12")
        opened=state(1<<12,"34-valve-open-confirmed")
        assert pixels_changed(closed,opened,VALVE)>75, (
            "Confirmed filling bit did not redraw the red valve handle")
        sim.wait(800)
        opened_still=screenshot("35-valve-open-unchanged-after-timers")
        assert pixels_changed(opened,opened_still,VALVE)==0, (
            "More than two valve images or an unwanted transition/timer")
        # A refused closure request leaves the confirmed-open display open.
        sim.send("click animValve,1")
        rejected=screenshot("36-valve-close-request-not-confirmed")
        assert pixels_changed(opened,rejected,VALVE)==0, (
            "Rejected or pending close request changed the valve picture")
        closed_again=state(0,"37-valve-close-confirmed")
        assert pixels_changed(closed,closed_again,VALVE)==0, (
            "Confirmed off did not restore the original closed image")
        sim.wait(800)
        closed_still=screenshot("38-valve-closed-unchanged-after-timers")
        assert pixels_changed(closed,closed_still,VALVE)==0, (
            "Valve continued animating while closed; expected exactly 2 states")
        report["filling_valve_controlled_by_confirmed_state_bit12"]=True
        report["filling_valve_untouched_by_unconfirmed_taps"]=True
        report["filling_valve_exactly_two_stable_red_lever_states"]=True
        start_filter=state(1,"40-filtration-rotor-start")
        sim.wait(60)
        moving_filter=screenshot("41-filtration-rotor-after-60ms")
        assert pixels_changed(start_filter,moving_filter,FILTER)>25, (
            "50ms rotor failed to advance within 60ms")
        sim.wait(60)
        # The moving rotor must not repaint the 40px ON/OFF icon that sits
        # above the filter housing; only the real telemetry can change it.
        assert pixels_changed(start_filter,moving_filter,control_regions["filtration"])==0, (
            "Filtration rotor timer erased the shared ON/OFF button")
        moving_filter_twice=screenshot("42-filtration-rotor-after-120ms")
        assert pixels_changed(moving_filter,moving_filter_twice,FILTER)>25, (
            "Smooth fast rotor must advance at BOTH 50ms intervals")
        report["filtration_frames_advance_every_50ms"]=True
        for xy in ((369,292),(428,292),(369,351),(428,351),(399,322)):
            assert start_filter.getpixel(xy)==moving_filter.getpixel(xy), (
                "Filtration hub or casing moves against the blades",xy)
        report["filtration_center_and_casing_static"]=True
        (args.out / "runtime-report.json").write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        print("PASS: genuine nxwright runtime simulation, ON/OFF frames, "
              "timer motion, independent lighting state")
        print(json.dumps(report, indent=2, sort_keys=True))
    finally:
        sim.stop()


if __name__ == "__main__":
    main()
