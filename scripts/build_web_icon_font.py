#!/usr/bin/env python3
"""Build the Material Symbols Rounded subset served by the ESP32 web interface.

The web interface no longer loads the icon font from Google: it uses
``data/webinterface/msr.woff2``, which keeps only the icons Flow.io uses.

Regenerate after adding an icon (the web tests list the missing ones):

    npm pack material-symbols@0.51.0 && tar xzf material-symbols-0.51.0.tgz
    pip install fonttools brotli
    python3 scripts/build_web_icon_font.py package/material-symbols-rounded.woff2

The source font is released under the Apache License 2.0 by Google.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))

from web_icon_names import NAMES_FILE, SUBSET_FILE, used_icon_names  # noqa: E402

FONT_OUT = ROOT / "data" / "webinterface" / "msr.woff2"
# Axis values used by the CSS (font-variation-settings). The optical size is
# fixed at 24: the few 20 and 32 settings differ only by a hair.
AXIS_LIMITS = {"FILL": (0, 1), "GRAD": 0, "wght": (500, 600), "opsz": 24}


def ligature_glyphs(font) -> dict[str, str]:
    """Map every icon name of the font to the glyph its ligature produces."""
    reverse_cmap = {glyph: chr(code) for code, glyph in font.getBestCmap().items()}
    names: dict[str, str] = {}
    for lookup in font["GSUB"].table.LookupList.Lookup:
        for subtable in lookup.SubTable:
            table = subtable.ExtSubTable if lookup.LookupType == 7 else subtable
            for first, ligatures in (getattr(table, "ligatures", None) or {}).items():
                for ligature in ligatures:
                    components = [first] + list(ligature.Component)
                    name = "".join(reverse_cmap.get(glyph, "\0") for glyph in components)
                    if "\0" not in name:
                        names[name] = ligature.LigGlyph
    return names


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    from fontTools import subset
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer

    font = TTFont(sys.argv[1], lazy=False)
    glyph_by_name = ligature_glyphs(font)
    NAMES_FILE.write_text("\n".join(sorted(glyph_by_name)) + "\n", encoding="utf-8")

    used = used_icon_names(set(glyph_by_name))
    cmap = font.getBestCmap()
    letters = {cmap[ord(c)] for c in "".join(used) if ord(c) in cmap}
    options = subset.Options()
    options.layout_features = ["rlig", "rclt", "liga"]
    # Keep only the ligatures of the icons kept, not every ligature the letters allow.
    options.layout_closure = False
    options.name_IDs = ["*"]
    options.notdef_outline = True
    subsetter = subset.Subsetter(options)
    subsetter.populate(glyphs=[glyph_by_name[name] for name in used] + sorted(letters))
    subsetter.subset(font)
    font = instancer.instantiateVariableFont(font, AXIS_LIMITS)
    font.flavor = "woff2"
    font.save(FONT_OUT)

    SUBSET_FILE.write_text(json.dumps(used, indent=0) + "\n", encoding="utf-8")
    print(f"{FONT_OUT.relative_to(ROOT)}: {len(used)} icons, {FONT_OUT.stat().st_size} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
