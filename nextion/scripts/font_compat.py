#!/usr/bin/env python3
"""Resolve a readable TrueType font for Nextion preview/sprite renderers.

Prefer DejaVu Sans on Linux, preserving the existing screenshot appearance.
On Windows and macOS use installed Arial TTF files. Do not bundle/distribute fonts.
"""
from __future__ import annotations

import os
from pathlib import Path

from PIL import ImageFont


def _font_candidates(bold: bool) -> tuple[str, ...]:
    dejavu = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    liberation = "LiberationSans-Bold.ttf" if bold else "LiberationSans-Regular.ttf"
    arial = "arialbd.ttf" if bold else "arial.ttf"
    mac_arial = "Arial Bold.ttf" if bold else "Arial.ttf"
    windows = Path(os.environ.get("WINDIR") or os.environ.get("SystemRoot") or "C:/Windows")
    return (
        f"/usr/share/fonts/truetype/dejavu/{dejavu}",
        f"/usr/share/fonts/truetype/liberation2/{liberation}",
        dejavu,  # Pillow/fontconfig may find DejaVu by family filename.
        str(windows / "Fonts" / arial),
        f"C:/Windows/Fonts/{arial}",
        arial,
        f"/System/Library/Fonts/Supplemental/{mac_arial}",
        f"/Library/Fonts/{mac_arial}",
    )


def load_font(size: int, *, bold: bool = False) -> ImageFont.FreeTypeFont:
    """Load at the requested *pixel* size (not S-scaled). Raise if unavailable."""
    if not isinstance(size, int) or size <= 0:
        raise ValueError(f"Invalid font pixel size: {size!r}")
    for candidate in _font_candidates(bold):
        try:
            return ImageFont.truetype(candidate, size)
        except OSError:
            continue
    weight = "bold" if bold else "regular"
    raise RuntimeError(
        f"No usable {weight} TrueType font for Nextion graphics. "
        "Install DejaVu Sans or use the system Windows/macOS Arial fonts."
    )
