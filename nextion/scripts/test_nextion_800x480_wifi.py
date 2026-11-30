#!/usr/bin/env python3
"""Check existing 800x480 RGB Wi-Fi atlas and native RSSI transitions.

Only validates existing Nextion graphics and HMI behavior. Does not alter the
common HMI, its images or model-specific 5/7-inch TFT firmware.
"""
from __future__ import annotations

import argparse
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageChops
from nxwright.mcp_server.headless import HeadlessSimulation
from render_nextion_800x480_wifi import ASSET_NAME, SOURCE, W, H, X, Y


def capture(simulator: HeadlessSimulation) -> Image.Image:
    with Image.open(BytesIO(simulator.screen(picture=True)["png"])) as image:
        return image.convert("RGB")


def snapshot(source: Path, level: int) -> Image.Image:
    simulator = HeadlessSimulation(source, page="pageHome")
    try:
        # Fixed RTC: screenshots must not change when a minute rolls over.
        for index, value in enumerate((2026, 11, 30, 12, 0, 0)):
            simulator.send(f"rtc{index}={value}")
        simulator.send("click bDateTime,1")
        simulator.send(f"globals.vaStates.val={level << 16}")
        simulator.send("click bUpdateBt,1")
        assert simulator.values(["vaPrevStates.val"])["vaPrevStates.val"] == level << 16
        return capture(simulator)
    finally:
        simulator.stop()


def check(source: Path, output: Path | None) -> None:
    with Image.open(source / "pictures" / ASSET_NAME) as image:
        assert image.size == (W * 5, H), "RGB RSSI atlas must be five 38x40 tiles"
        assert image.mode in ("RGB", "RGBA"), "Unexpected RSSI atlas pixel mode"
        atlas = image.convert("RGB")
    tiles = [atlas.crop((i * W, 0, (i + 1) * W, H)) for i in range(5)]
    assert len({tile.tobytes() for tile in tiles}) == 5, "Five distinct Wi-Fi RSSI levels required"
    assert any(max(rgb) - min(rgb) > 40
               for tile in tiles[1:]
               for y in range(H)
               for x in range(W)
               for rgb in (tile.getpixel((x, y)),)), "Existing multicolor design unexpectedly lost"
    expected = [snapshot(source, i) for i in range(5)]
    if output:
        output.mkdir(parents=True, exist_ok=True)
        for i, image in enumerate(expected):
            image.save(output / f"pageHome-wifi-{i}.png")
    assert len({im.crop((X, Y, X + W, Y + H)).tobytes() for im in expected}) == 5
    simulator = HeadlessSimulation(source, page="pageHome")
    try:
        for i, value in enumerate((2026, 11, 30, 12, 0, 0)):
            simulator.send(f"rtc{i}={value}")
        simulator.send("click bDateTime,1")
        for level in (0, 1, 2, 3, 4, 4, 2, 0, 3, 1, 0):
            simulator.send(f"globals.vaStates.val={level << 16}")
            simulator.send("click bUpdateBt,1")
            assert ImageChops.difference(capture(simulator), expected[level]).getbbox() is None, level
    finally:
        simulator.stop()
    print("PASS: existing 800x480 RGB RSSI atlas, five states and HMI transitions")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=SOURCE)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    check(args.source, args.output)
