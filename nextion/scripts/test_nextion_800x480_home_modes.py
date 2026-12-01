#!/usr/bin/env python3
"""Exercise the shared Home HMI, including an unchanged 035 receiving new bits.

Run with the pinned nxwright Python. --reference must be an extraction of the
user's original HMI, and --source an extraction of the rebuilt candidate.
"""
from __future__ import annotations

import argparse
from io import BytesIO
from itertools import product
from pathlib import Path
import tomllib

from PIL import Image, ImageChops
from nxwright.mcp_server.headless import HeadlessSimulation
from nxwright.project.zi_font import font_facts

from hmi_reference_preview import inventory

BUTTONS = ("btAuto", "btAutoORP", "btAutoPH")
BOXES = ((39, 91, 159, 161), (178, 91, 298, 161), (317, 91, 437, 161))


def simulation(source: Path, page: str) -> HeadlessSimulation:
    sim = HeadlessSimulation(source, page=page)
    sim.wait(1000)
    for index, value in enumerate((2026, 12, 1, 12, 0, 0)):
        sim.send(f"rtc{index}={value}")
    # Advancing simulation time refreshes RTC from the host, so set the fixed
    # clock afterwards and explicitly redraw it where the page has one.
    components = {component["name"] for component in sim.components()}
    for clock in ("bDateTime", "bClockUpdate"):
        if clock in components:
            sim.send(f"click {clock},1")
    return sim


def screen(sim: HeadlessSimulation) -> Image.Image:
    with Image.open(BytesIO(sim.screen(picture=True)["png"])) as image:
        return image.convert("RGB")


def state(mode: int, treatment: int, ph: int) -> int:
    legacy = (4 << 16) | (1 << 7) | (1 << 8)
    if mode:
        legacy |= 1 << 3
    if mode == 2:
        legacy |= 1 << 6
    if mode == 1:
        legacy |= (ph != 0) << 4
        legacy |= (treatment == 1) << 5
    return legacy | (treatment << 19) | (ph << 21)


def update(sim: HeadlessSimulation, bits: int) -> None:
    sim.send(f"globals.vaStates.val={bits}")
    sim.send("click bUpdateBt,1")


def verify_modes(source: Path, output: Path) -> None:
    app = tomllib.loads((source / "app.toml").read_text())
    font = font_facts((source / "fonts/Montserra_24_medium.zi").read_bytes())
    sim = simulation(source, "pageHome")
    fields = [f"{name}.{attribute}" for name in BUTTONS for attribute in ("val", "txt")]
    try:
        for mode, treatment, ph in product(range(3), range(4), range(3)):
            bits = state(mode, treatment, ph)
            update(sim, bits)
            enabled = mode == 1
            expected = (
                (int(mode != 0), ("Off", "Auto", "Hiver")[mode]),
                (int(enabled and treatment != 0),
                 ("Off", "Chlore", "Electro", "Oxygène")[treatment] if enabled else "Off"),
                (int(enabled and ph != 0), ("Off", "pH-", "pH+")[ph] if enabled else "Off"),
            )
            actual = sim.values(fields)
            for name, (value, label) in zip(BUTTONS, expected):
                # The original HMI uses an UTF-8 font in an ISO-8859-15 app.
                # Read the bytes as the embedded font does, not as the app does.
                text = actual[f"{name}.txt"].encode(app["encoding"]).decode(font.encoding)
                assert (actual[f"{name}.val"], text) == (value, label), (mode, treatment, ph, actual)
            before = screen(sim)
            if ph == 2:
                before.save(output / f"home-mode-{mode}-treatment-{treatment}.png")
            # Mode sends the existing cycle command, but never invents state
            # while waiting for Flow.io. The other two controls are indicators.
            for x in (99, 238, 377):
                sim.press(x, 126)
                sim.release()
                assert sim.values(fields) == actual, (mode, treatment, ph, x)
            sim.send("page pageCfgMenu")
            sim.send("page pageHome")
            assert sim.values(fields) == actual
            sim.send("sleep=1")
            sim.send("sleep=0")
            sim.wait(1000)
            assert sim.values(fields) == actual
        # Reserved pH value and an old firmware without extension fail to Off.
        update(sim, state(1, 0, 3))
        assert sim.values(["btAutoPH.val", "btAutoPH.txt"]) == {
            "btAutoPH.val": 0, "btAutoPH.txt": "Off"}
        update(sim, (1 << 3) | (1 << 4) | (1 << 5))
        assert sim.values(["btAutoORP.val", "btAutoPH.val"]) == {
            "btAutoORP.val": 0, "btAutoPH.val": 0}
    finally:
        sim.stop()
    print("PASS: 36 configurations, transitions, touch, Home return, wake, reserved values")


def verify_reference(source: Path, reference: Path, output: Path) -> None:
    original, candidate = inventory(reference), inventory(source)
    assert original.keys() == candidate.keys()
    changed = {name for name in original if original[name] != candidate[name]}
    assert changed == {"pages/pageHome.nx", "pages/pageHome.page.toml"}, changed
    before = original["pages/pageHome.page.toml"][1]
    after = candidate["pages/pageHome.page.toml"][1]
    # Only the two stale initial labels change in component metadata.
    for component in before["component"]:
        if component["name"] in ("btAutoORP", "btAutoPH"):
            component["txt"] = "Off"
    assert before == after, "Component geometry, identities, order or fonts changed"
    app = tomllib.loads((source / "app.toml").read_text())
    for page in app["pages"]:
        old, new = simulation(reference, page), simulation(source, page)
        try:
            a, b = screen(old), screen(new)
            side = Image.new("RGB", (a.width * 2, a.height))
            side.paste(a, (0, 0))
            side.paste(b, (a.width, 0))
            side.save(output / f"comparison-{page}.png")
            diff = ImageChops.difference(a, b)
            if page == "pageHome":
                for box in BOXES:
                    diff.paste(0, box)
            assert diff.getbbox() is None, f"Unexpected pixel changes on {page}"
            if page == "pageHome":
                # All existing indicators, including RSSI, must keep matching
                # the user's HMI as the new metadata changes alongside them.
                for mode, treatment, ph, rssi in product(range(3), range(4), range(3), range(5)):
                    bits = (state(mode, treatment, ph) & ~(7 << 16)) | (rssi << 16)
                    update(old, bits & ((1 << 19) - 1))
                    update(new, bits)
                    diff = ImageChops.difference(screen(old), screen(new))
                    for box in BOXES:
                        diff.paste(0, box)
                    assert diff.getbbox() is None, (mode, treatment, ph, rssi)
        finally:
            old.stop()
            new.stop()
    print("PASS: all pages compared; pixels outside the three buttons unchanged")


def verify_legacy(source: Path) -> None:
    for page in ("pageHome", "pageHomeSwtch"):
        for mode, treatment, ph in product(range(3), range(4), range(3)):
            bits = state(mode, treatment, ph)
            old, extended = simulation(source, page), simulation(source, page)
            try:
                for sim, value in ((old, bits & ((1 << 19) - 1)), (extended, bits)):
                    sim.send(f"globals.vaStates.val={value}")
                    sim.wait(1000)
                assert ImageChops.difference(screen(old), screen(extended)).getbbox() is None, (
                    page, mode, treatment, ph)
            finally:
                old.stop()
                extended.stop()
    print("PASS: unchanged 035 Home and Functions ignore extension in all 36 configurations")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--legacy-source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    verify_modes(args.source, args.output)
    verify_reference(args.source, args.reference, args.output)
    verify_legacy(args.legacy_source)
