#!/usr/bin/env python3
"""Read-only asset inventory for the existing 3.5" Nextion HMI.

Never equate unreferenced pictures with safe removals: indirect references
and fixed numeric xpic IDs can exist. This is diagnostic only.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import re
import sys
import tomllib

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source"
APP = tomllib.loads((SRC / "app.toml").read_text(encoding="utf-8"))
PAGES = SRC / "pages"


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def image_stats(name: str, all_text: str) -> dict:
    filename = SRC / "pictures" / (name + ".png")
    with Image.open(filename) as im:
        rgb = im.convert("RGB")
        width, height = rgb.size
        extrema = rgb.getextrema()
        uniform = all(lo == hi for lo, hi in extrema)
        pixel_digest = hashlib.sha256(rgb.tobytes()).hexdigest()
    explicit = len(re.findall(r"(?<![A-Za-z0-9_])" + re.escape(name) + r"(?![A-Za-z0-9_])", all_text))
    return dict(name=name, pixels=width * height, width=width, height=height,
                rgb565_bytes=width * height * 2, png_bytes=filename.stat().st_size,
                pixel_digest=pixel_digest, uniform=uniform, static_refs=explicit)


def main() -> None:
    report = []
    code = "\n".join(f.read_text(encoding="utf-8") for f in PAGES.iterdir() if f.suffix in (".nx", ".toml"))
    for name in APP["pictures"]:
        report.append(image_stats(name, code))
    fonts = []
    for name in APP["fonts"]:
        path = SRC / "fonts" / (name + ".zi")
        fonts.append(dict(name=name, size=path.stat().st_size,
                          static_refs=len(re.findall(r"\b" + re.escape(name) + r"\b", code))))
    digest_to_items: dict[str, list[str]] = {}
    for item in report:
        digest_to_items.setdefault(item["pixel_digest"], []).append(item["name"])
    duplicate_groups = [group for group in digest_to_items.values() if len(group) > 1]
    result = {
        "model": "NX4832K035_011",
        "picture_count": len(report), "font_count": len(fonts),
        "picture_rgb565_total_bytes": sum(x["rgb565_bytes"] for x in report),
        "font_file_total_bytes": sum(x["size"] for x in fonts),
        "picture_png_total_bytes": sum(x["png_bytes"] for x in report),
        "uniform_picture_ids": [x["name"] for x in report if x["uniform"]],
        "without_literal_picture_reference": [x["name"] for x in report if not x["static_refs"]],
        "without_literal_font_reference": [x["name"] for x in fonts if not x["static_refs"]],
        "exact_rgb_pixel_duplicate_groups": duplicate_groups,
        "pictures": sorted(report, key=lambda x: -x["rgb565_bytes"]),
        "fonts": sorted(fonts, key=lambda x: -x["size"]),
    }
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / ".pio/nextion-35-audit.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print("3.5 INCH NEXTION ACTUAL RESOURCE AUDIT")
    print("images", result["picture_count"], "fonts", result["font_count"])
    print("source RGB565 pixels bytes", result["picture_rgb565_total_bytes"])
    print("font zi bytes", result["font_file_total_bytes"])
    print("direct literal image references", len(report)-len(result["without_literal_picture_reference"]))
    print("no literal image-name reference (may be used by numeric alias!)",
          result["without_literal_picture_reference"])
    print("no literal font-name reference (not proof of unused fonts)",
          result["without_literal_font_reference"])
    print("pixel-identical picture groups", duplicate_groups)
    print("top 25 RGB565 estimates: ")
    for x in result["pictures"][:25]:
        print(f'  {x["name"]} {x["width"]}x{x["height"]} raw={x["rgb565_bytes"]:,}B png={x["png_bytes"]:,}B refs={x["static_refs"]} uniform={x["uniform"]}')
    print("font sizes:")
    for x in result["fonts"]:
        print(f'  {x["name"]} {x["size"]:,}B refs={x["static_refs"]}')

    # Verify whether the two visually similar Settings/Alarms backgrounds
    # really share pixel-identical rows. A shared full-size source + a
    # cropped footer could save a large 480x320 RGB565 picture.
    from PIL import ImageChops
    with Image.open(SRC / "pictures/picture-0042.png") as settings_im, \
         Image.open(SRC / "pictures/picture-0062.png") as alarms_im:
        settings = settings_im.convert("RGB")
        alarms = alarms_im.convert("RGB")
        if settings.size != (480, 320) or alarms.size != (480, 320):
            raise AssertionError("Unexpected 3.5 Settings/Alarms background size")
        diff = ImageChops.difference(settings, alarms)
        differences = [
            y for y in range(320)
            if ImageChops.difference(settings.crop((0, y, 480, y+1)),
                                     alarms.crop((0, y, 480, y+1))).getbbox() is not None
        ]
        rows_same = [y for y in range(320) if y not in set(differences)]
        top_first_difference = min(differences) if differences else None
        unique_pixels = sum(1 for x, y in ((x, y) for y in range(320) for x in range(480))
                            if settings.getpixel((x, y)) != alarms.getpixel((x, y)))
        print("BACKGROUND_PIXEL_DIFF Settings=0042 vs Alarms=0062")
        print("  differing rows:", len(differences), "first:", top_first_difference)
        print("  identical rows:", len(rows_same))
        print("  differing pixels:", unique_pixels, "of", 480*320)
        print("  diff bounding rectangle:", diff.getbbox())
        changed_ranges = []
        for y in differences:
            if not changed_ranges or y > changed_ranges[-1][1] + 1:
                changed_ranges.append([y, y])
            else:
                changed_ranges[-1][1] = y
        print("  contiguous changed ranges:", changed_ranges)
        result["settings_alarms_background_diff"] = {
            "first_different_row": top_first_difference,
            "differing_row_count": len(differences),
            "differing_pixel_count": unique_pixels,
            "diff_bounds": diff.getbbox(),
        }
        out.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print("REPORT", out)


if __name__ == "__main__":
    main()
