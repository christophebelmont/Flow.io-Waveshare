#!/usr/bin/env python3
"""Check transparent Wi-Fi pixels and native RSSI transitions on the shared HMI.

Use --source with a re-extracted, built HMI to test the actual encoded images.
"""
from __future__ import annotations

import argparse
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageChops
from nxwright.mcp_server.headless import HeadlessSimulation

from render_nextion_800x480_wifi import ASSET_NAME, SOURCE, W, H, X, Y


def home_simulation(source: Path) -> HeadlessSimulation:
    simulator = HeadlessSimulation(source, page="pageHome")
    # Use fixed RTC values: comparisons must not depend on a minute rolling
    # over between two independent simulator instances.
    for index, value in enumerate((2026, 11, 30, 12, 0, 0)):
        simulator.send(f"rtc{index}={value}")
    simulator.send("click bDateTime,1")
    return simulator


def screenshot(simulator: HeadlessSimulation) -> Image.Image:
    with Image.open(BytesIO(simulator.screen(picture=True)["png"])) as image:
        return image.convert("RGB")


def set_level(simulator: HeadlessSimulation, level: int) -> Image.Image:
    simulator.send(f"globals.vaStates.val={level << 16}")
    simulator.send("click bUpdateBt,1")
    assert simulator.values(["vaPrevStates.val"])["vaPrevStates.val"] == level << 16
    return screenshot(simulator)


def check(source: Path, output: Path | None) -> None:
    atlas = Image.open(source / "pictures" / ASSET_NAME).convert("RGBA")
    assert atlas.size == (5 * W, H)
    # Alpha survives Nextion's P-series compressed image encoding.
    alpha = atlas.getchannel("A")
    assert alpha.getextrema() == (0, 255)
    assert any(0 < value < 255 for value in alpha.tobytes())
    # RGB565 can round neutral R/G/B channels differently by up to 7 units.
    # Check the actual atlas, including its re-extracted encoded form.
    for level in range(5):
        tile = atlas.crop((level * W, 0, (level + 1) * W, H))
        for y in range(H):
            for x in range(W):
                r, g, b, a = tile.getpixel((x, y))
                assert max(r, g, b) - min(r, g, b) <= 7
        for segment, y in enumerate((29, 19, 13, 8)):
            r, g, b, a = tile.getpixel((19, y))
            if segment < level:
                assert r >= 245 and a >= 245, (level, segment)
            else:
                assert 140 <= r <= 180 and 90 <= a <= 130, (level, segment)

    expected = {}
    for level in range(5):
        simulator = home_simulation(source)
        try:
            expected[level] = set_level(simulator, level)
            if output:
                output.mkdir(parents=True, exist_ok=True)
                expected[level].save(output / f"pageHome-wifi-{level}.png")
        finally:
            simulator.stop()
    assert len({image.crop((X, Y, X + W, Y + H)).tobytes()
                for image in expected.values()}) == 5

    simulator = home_simulation(source)
    try:
        # Ascending, descending and repeated levels must equal a fresh page.
        # Without restoring the wallpaper, alpha accumulates and old white
        # arcs survive a falling signal; comparing all pixels detects this.
        for level in (0, 1, 2, 3, 4, 4, 3, 2, 1, 0, 4, 0):
            actual = set_level(simulator, level)
            assert ImageChops.difference(actual, expected[level]).getbbox() is None, level
        for level in (5, 6, 7):
            assert ImageChops.difference(set_level(simulator, level), expected[0]).getbbox() is None
        simulator.send("page pageCfgMenu")
        simulator.send("page pageHome")
        assert ImageChops.difference(set_level(simulator, 4), expected[4]).getbbox() is None
        simulator.send("sleep=1")
        simulator.send("sleep=0")
        assert ImageChops.difference(set_level(simulator, 4), expected[4]).getbbox() is None
    finally:
        simulator.stop()
    print("PASS: PNG alpha, five RSSI states, rising/falling/repeated levels, Home return and wake")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    check(args.source, args.output)
