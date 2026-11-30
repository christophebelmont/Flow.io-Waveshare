#!/usr/bin/env python3
"""Check native font loading and fallback paths on Linux, Windows and macOS."""
from __future__ import annotations

from pathlib import Path
import os
from unittest.mock import patch

from PIL import Image, ImageChops, ImageDraw

from font_compat import _font_candidates, load_font
from render_nx_home import font as home_font, preview_font, S as HOME_SCALE
from render_nx_dosers import _font as doser_font, S as DOSER_SCALE


ROOT = Path(__file__).resolve().parents[2]

# Exercise actual installed fonts (Windows/macOS Arial; Linux DejaVu Sans).
for bold in (False, True):
    font = load_font(14, bold=bold)
    im = Image.new("RGB", (240, 40), (4, 18, 37))
    background = im.copy()
    drawer = ImageDraw.Draw(im)
    drawer.text((4, 4), "Éclairage – Température 26°", font=font, fill="white")
    assert ImageChops.difference(im, background).getbbox() is not None

# Simulate Linux DejaVu being unavailable while the Windows font exists.
# This works on all CI platforms without copying system fonts.
for bold, basename in ((False, "arial.ttf"), (True, "arialbd.ttf")):
    with patch.dict(os.environ, {"WINDIR": r"C:\Windows"}):
        attempted = []
        sentinel = object()

        def mock_truetype(name, size, *args, **kwargs):
            attempted.append(str(name))
            if str(name).replace("\\", "/").lower().endswith("/fonts/" + basename):
                assert size == 14
                return sentinel
            raise OSError("font deliberately missing")

        with patch("font_compat.ImageFont.truetype", side_effect=mock_truetype):
            result = load_font(14, bold=bold)

        assert result is sentinel, attempted
        assert any("/usr/share/fonts/" in name for name in attempted)
        assert any("Windows" in name for name in attempted)

# macOS uses different filenames for Arial and stores system fonts in
# Supplemental on current releases; older installations use /Library/Fonts.
for directory in ("/System/Library/Fonts/Supplemental", "/Library/Fonts"):
    for bold, basename in ((False, "Arial.ttf"), (True, "Arial Bold.ttf")):
        expected = f"{directory}/{basename}"
        candidates = _font_candidates(bold)
        index = candidates.index(expected)
        sentinel = object()
        with patch("font_compat.ImageFont.truetype",
                   side_effect=[OSError("font deliberately missing")] * index
                   + [sentinel]) as truetype:
            assert load_font(14, bold=bold) is sentinel
        assert [call.args for call in truetype.call_args_list] == [
            (candidate, 14) for candidate in candidates[:index + 1]
        ]

# Home and dosers must use the same resolver at their production and preview
# sizes; otherwise the portability gate passes but the next build step fails.
for renderer, size in ((home_font, 14 * HOME_SCALE),
                       (preview_font, 14), (doser_font, 14 * DOSER_SCALE)):
    assert renderer(14).size == size

for script, needle in (
    ("render_nx_switches.py", "f=load_font(14, bold=True)"),
    ("render_nx_config.py", "f=load_font(size, bold=False)"),
    ("render_nx_reboot.py", "f=load_font(size, bold=True)"),
):
    source = (ROOT / "nextion/scripts" / script).read_text(encoding="utf-8")
    assert "from font_compat import load_font" in source, script
    assert needle in source, script
    assert 'ImageFont.truetype("/usr/share/' not in source, script
    assert 'ImageFont.truetype("DejaVuSans' not in source, script

assert _font_candidates(True) != _font_candidates(False)
print("PASS: real local fonts, Windows/macOS Arial fallbacks and preview renderers")
