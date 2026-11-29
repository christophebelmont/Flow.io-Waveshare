#!/usr/bin/env python3
"""Prevent Linux-only font paths in Nextion renderers (Windows regression)."""
from __future__ import annotations

from pathlib import Path
import os
from unittest.mock import patch

from PIL import Image, ImageDraw

from font_compat import _font_candidates, load_font


ROOT = Path(__file__).resolve().parents[2]

# Exercise actual installed fonts (Windows native Arial; Linux DejaVu Sans).
for bold in (False, True):
    font = load_font(14, bold=bold)
    im = Image.new("RGB", (240, 40), (4, 18, 37))
    drawer = ImageDraw.Draw(im)
    drawer.text((4, 4), "Éclairage – Température 26°", font=font, fill="white")
    assert im.getbbox() is not None

# Simulate Linux DejaVu being unavailable while the Windows font exists.
# This works on both Linux and Windows CI without copying system fonts.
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
print("PASS: real local fonts, Windows Arial fallback and all three preview renderers")
