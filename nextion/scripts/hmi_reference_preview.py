#!/usr/bin/env python3
"""Check exact Nextion HMI roundtrips and render genuine nxwright page previews.

Run ONLY inside the pinned nxwright virtualenv (provides Pillow + headless).
Nothing in the input HMI or nxwright source is ever modified.
"""
from __future__ import annotations

import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
import tomllib

from PIL import Image
from nxwright.mcp_server.headless import HeadlessSimulation


def inventory(root: Path) -> dict:
    entries = {}
    for item in sorted(root.rglob("*")):
        if not item.is_file() or "__pycache__" in item.parts:
            continue
        rel = item.relative_to(root).as_posix()
        if item.suffix == ".toml":
            value = tomllib.loads(item.read_text(encoding="utf-8"))
            if rel == "app.toml":
                # nxwright uses the chosen output HMI filename as an app label.
                # This display-only name may differ in a roundtrip.
                value.pop("name", None)
            entries[rel] = ("toml", value)
        elif item.suffix == ".nx":
            entries[rel] = ("nx", item.read_text(encoding="utf-8").replace("\r\n", "\n"))
        elif item.suffix.lower() in (".png", ".jpg", ".jpeg", ".bmp", ".gif"):
            with Image.open(item) as image:
                rgba = image.convert("RGBA")
                entries[rel] = (
                    "pixels", rgba.size,
                    hashlib.sha256(rgba.tobytes()).hexdigest())
        else:
            entries[rel] = ("bytes", hashlib.sha256(item.read_bytes()).hexdigest())
    return entries


def _canonical_text_alignment_defaults(entries: dict) -> None:
    """NXWright omits explicit xcen/ycen=1 when extracting native Editor HMI.

    Nextion text's native default is centre alignment. Only the exact value 1
    of these two fields may be normalized. All other fields and image pixels
    retain byte/semantic identity checks, and this exception is opt-in.
    """
    for path, entry in entries.items():
        if entry[0] != "toml" or not path.endswith(".page.toml"):
            continue
        data = entry[1]
        for component in data.get("component", []):
            if component.get("type") != "text":
                continue
            for key in ("xcen", "ycen"):
                if component.get(key) == 1:
                    component.pop(key)


def compare(original: Path, rebuilt: Path,
            *, canonical_text_center_defaults: bool = False) -> None:
    a, b = inventory(original), inventory(rebuilt)
    if canonical_text_center_defaults:
        _canonical_text_alignment_defaults(a)
        _canonical_text_alignment_defaults(b)
    missing = sorted(a.keys() ^ b.keys())
    changed = sorted(name for name in a.keys() & b.keys() if a[name] != b[name])
    if missing or changed:
        raise RuntimeError(
            f"Roundtrip is not lossless: files added/removed={missing}, "
            f"changed data={changed}")
    print(f"[HMI MASTER] Roundtrip source equivalence verified: {len(a)} items")


def render(source: Path, output: Path, model: str, page_name=None) -> None:
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    pages = app.get("pages")
    expected = (480, 320) if model == "NX4832K035_011" else (800, 480)
    if not isinstance(pages, list) or not pages:
        raise RuntimeError("HMI has no valid page list")
    if page_name is not None:
        if page_name not in pages:
            raise ValueError(f"Unknown page: {page_name}")
        pages = [page_name]
    output.mkdir(parents=True, exist_ok=True)
    records = []
    for page in pages:
        if not isinstance(page, str) or not re.fullmatch(r"[a-zA-Z0-9_-]+", page):
            raise RuntimeError(f"Invalid Nextion page: {page!r}")
        sim = HeadlessSimulation(source, page=page)
        try:
            screenshot = sim.screen(picture=True)
            content = screenshot.get("png")
            if screenshot.get("page") != page or not isinstance(content, bytes):
                raise RuntimeError(f"Invalid screenshot of {page}")
            with Image.open(BytesIO(content)) as im:
                im.load()
                if im.size != expected:
                    raise RuntimeError(f"{page}: screenshot {im.size} != {expected}")
            path = output / f"{model}-{page}.png"
            path.write_bytes(content)
            records.append({"page": page, "name": path.name,
                            "sha256": hashlib.sha256(content).hexdigest()})
            print(f"[HMI MASTER] Native preview: {path.name}", flush=True)
        finally:
            sim.stop()
    (output / f"{model}-pages.json").write_text(
        json.dumps({"model": model, "pages": records}, indent=2) + "\n",
        encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    check = sub.add_parser("compare")
    check.add_argument("original", type=Path)
    check.add_argument("rebuilt", type=Path)
    check.add_argument("--canonical-text-center-defaults", action="store_true")
    preview = sub.add_parser("preview")
    preview.add_argument("source", type=Path)
    preview.add_argument("output", type=Path)
    preview.add_argument("--model", required=True)
    preview.add_argument("--page")
    args = parser.parse_args()
    if args.action == "compare":
        compare(args.original, args.rebuilt,
                canonical_text_center_defaults=args.canonical_text_center_defaults)
    else:
        render(args.source, args.output, args.model, args.page)


if __name__ == "__main__":
    main()

