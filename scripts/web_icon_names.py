"""Icon names the web interface can draw with the Material Symbols font.

An icon is drawn by writing its name in an element using the icon font: the
font turns the name into the icon. Names come from the web assets and from the
firmware, which sends some of them (activity log, PoolLogic controls).
"""

from __future__ import annotations

import json
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAMES_FILE = ROOT / "scripts" / "material_symbols_names.txt"
SUBSET_FILE = ROOT / "scripts" / "web_icon_font.json"

WEB_SOURCES = (
    "data/webinterface/app.js",
    "data/webinterface/app-core.js",
    "data/webinterface/app-core.css",
    "data/webinterface/sh.html",
    "data/webinterface/modbus.js",
)
FIRMWARE_SOURCES = ("src", "scripts/generate_runtimeui_manifest.py")


def all_font_names() -> set[str]:
    return set(NAMES_FILE.read_text(encoding="utf-8").split())


def subset_names() -> list[str]:
    return json.loads(SUBSET_FILE.read_text(encoding="utf-8"))


def used_icon_names(font_names: set[str]) -> list[str]:
    """Every word of the web assets, and every whole firmware string, that names an icon."""
    used: set[str] = set()
    for relative in WEB_SOURCES:
        text = (ROOT / relative).read_text(encoding="utf-8")
        used.update(word for word in re.findall(r"[a-z][a-z0-9_]*", text) if word in font_names)
    files = subprocess.check_output(
        ["git", "ls-files", *FIRMWARE_SOURCES], cwd=ROOT, text=True).split()
    for relative in files:
        if not relative.endswith((".cpp", ".h", ".py")):
            continue
        text = (ROOT / relative).read_text(encoding="utf-8", errors="replace")
        used.update(word for word in re.findall(r'"([a-z][a-z0-9_]*)"', text) if word in font_names)
    return sorted(used)
