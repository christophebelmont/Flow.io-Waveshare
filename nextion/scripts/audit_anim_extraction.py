"""Read-only inventory of the actual NXWright extraction, not a layout authority."""
import argparse
import hashlib
import json
import re
import tomllib
from pathlib import Path

def audit(source):
    source = Path(source)
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    pages = app["pages"]
    if len(pages) <= 10 or pages[10] != "pageHomeAnim" or pages.count("pageHomeAnim") != 1 or "pageHomeOrigin" not in pages:
        raise ValueError("Unexpected page inventory")
    page = source / "pages/pageHomeAnim.page.toml"
    events = source / "pages/pageHomeAnim.nx"
    raw = page.read_text(encoding="utf-8")
    code = events.read_text(encoding="utf-8")
    data = tomllib.loads(raw)
    header = raw.split("\n[[component]]", 1)[0]
    background = re.search(r'(?m)^pic = "(picture-\d+)"$', header)
    if not background:
        raise ValueError("Missing explicit background")
    bg = background.group(1)
    if bg not in app["pictures"]:
        raise ValueError("Unregistered background")
    picture = source / "pictures" / (bg + ".png")
    components = data.get("component", [])
    if not components:
        raise ValueError("No extracted components")
    return {
        "page": "pageHomeAnim", "page_index": 10, "pages": pages,
        "page_sha256": hashlib.sha256(page.read_bytes()).hexdigest(),
        "events_sha256": hashlib.sha256(events.read_bytes()).hexdigest(),
        "background": bg,
        "background_sha256": hashlib.sha256(picture.read_bytes()).hexdigest(),
        "components": components,
        "event_handlers": re.findall(r"(?m)^on [^\n]+:", code),
        "picture_references": sorted(set(re.findall(r"picture-\d+", raw + "\n" + code))),
        "background_references_outside_header": len(re.findall(r"(?<![\w-])" + re.escape(bg) + r"(?![\w-])", raw[len(header):] + "\n" + code)),
        "status": "INVENTORY_ONLY",
        "unverified": ["numeric picture references", "runtime touch behavior", "animation pivots", "needle calibration"]
    }

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    args = parser.parse_args()
    print(json.dumps(audit(args.source), indent=2, default=str))
