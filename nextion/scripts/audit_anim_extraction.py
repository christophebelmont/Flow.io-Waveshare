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

def page_names(source):
    """Read only the page registry before asking for the target."""
    pages = tomllib.loads((Path(source) / "app.toml").read_text(encoding="utf-8"))["pages"]
    if not pages or len(set(pages)) != len(pages):
        raise ValueError("Invalid page inventory")
    return pages


def inventory(source, selected=None, master=None):
    """Detail selected pages and direct page dependencies only."""
    source = Path(source)
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    pages = app["pages"]
    if not pages or len(set(pages)) != len(pages):
        raise ValueError("Invalid page inventory")
    selected = list(selected or pages)
    if not set(selected).issubset(pages):
        raise ValueError("Unknown selected page")
    result = []
    pending = set(selected)
    for name in selected:
        code = (source / "pages" / (name + ".nx")).read_text(encoding="utf-8")
        pending.update(p for p in pages if re.search(r"(?<!\w)" + re.escape(p) + r"(?!\w)", code))
    for index, name in enumerate(pages):
        if name not in pending:
            continue
        page = source / "pages" / (name + ".page.toml")
        events = source / "pages" / (name + ".nx")
        raw = page.read_text(encoding="utf-8")
        code = events.read_text(encoding="utf-8")
        data = tomllib.loads(raw)
        header = data["page"]
        if header["name"] != name:
            raise ValueError("Page name mismatch: " + name)
        components = data.get("component", [])
        combined = raw + "\n" + code
        result.append({
            "name": name, "index": index, "selected": name in selected,
            "header": header, "components": components,
            "page_sha256": hashlib.sha256(page.read_bytes()).hexdigest(),
            "events_sha256": hashlib.sha256(events.read_bytes()).hexdigest(),
            "event_handlers": re.findall(r"(?m)^on [^\n]+:", code),
            "event_source": code,
            "picture_references": sorted(set(re.findall(r"picture-\d+", combined))),
            "font_references": sorted(set(re.findall(r'(?m)^font = "([^"]+)"', raw))),
            "page_references": [p for p in pages if p != name and
                                re.search(r"(?<!\w)" + re.escape(p) + r"(?!\w)", code)],
        })
    sizes = {(p["header"]["w"], p["header"]["h"]) for p in result}
    if len(sizes) != 1:
        raise ValueError("Inconsistent page dimensions")
    version = re.search(r"-(\d+\.\d+\.\d+)$", app.get("name", ""))
    return {"name": app.get("name"), "screen": app.get("screen"),
            "rotation": app.get("rotation"), "resolution": list(next(iter(sizes))),
            "version": version.group(1) if version else None,
            "master": str(master) if master else None,
            "master_sha256": hashlib.sha256(Path(master).read_bytes()).hexdigest() if master else None,
            "pictures": app.get("pictures", []), "fonts": app.get("fonts", []),
            "pages": result, "page_names": pages, "selected_pages": selected,
            "status": "INVENTORY_ONLY",
            "unverified": ["transitive and dynamic dependencies", "numeric resource references",
                           "master/extraction correspondence (verified by extraction pipeline)",
                           "runtime behavior"]}

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--all-pages", action="store_true")
    parser.add_argument("--page", action="append")
    parser.add_argument("--master", type=Path)
    args = parser.parse_args()
    report = inventory(args.source, args.page, args.master) if args.all_pages or args.page or args.master else audit(args.source)
    print(json.dumps(report, indent=2, default=str))
