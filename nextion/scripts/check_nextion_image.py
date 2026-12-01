#!/usr/bin/env python3
"""Verify a generated Nextion picture against Editor HMI extraction.

Run with the nxwright virtualenv Python, which supplies Pillow on all hosts.
Emit one JSON result; keep difference artwork inside the sync review session.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops


def compare(generated: Path, editor: Path, diff_path: Path) -> dict:
    if not generated.is_file() or not editor.is_file():
        return {"validated": False, "detail": "image missing from renderer or extracted HMI"}
    with Image.open(generated) as a, Image.open(editor) as b:
        if a.size != b.size:
            return {"validated": False,
                    "detail": f"dimensions: renderer={a.size}, HMI={b.size}"}
        difference = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
        maximum = tuple(extrema[1] for extrema in difference.getextrema())
        if max(maximum) <= 8:
            return {"validated": True,
                    "detail": f"RGB565 rounding verified (max channel delta={maximum})"}
        diff_path.parent.mkdir(parents=True, exist_ok=True)
        difference.save(diff_path)
        return {"validated": False,
                "detail": f"pixel mismatch (max channel delta={maximum}), see {diff_path}"}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("generated", type=Path)
    parser.add_argument("editor", type=Path)
    parser.add_argument("diff", type=Path)
    args = parser.parse_args()
    print(json.dumps(compare(args.generated, args.editor, args.diff)))


if __name__ == "__main__":
    main()
