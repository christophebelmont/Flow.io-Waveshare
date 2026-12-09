"""Compare real extraction inventories; never grant visual approval."""
import argparse
import json
from pathlib import Path

def compare(before, after):
    def index(data):
        result = {}
        for component in data["components"]:
            name = component["name"]
            if name in result:
                raise ValueError(f"Duplicate component: {name}")
            result[name] = component
        return result
    a, b = index(before), index(after)
    return {
        "page_inventory_changed": before["pages"] != after["pages"],
        "background_changed": before["background_sha256"] != after["background_sha256"],
        "components_added": sorted(b.keys() - a.keys()),
        "components_removed": sorted(a.keys() - b.keys()),
        "components_changed": sorted(k for k in a.keys() & b.keys() if a[k] != b[k]),
        "events_changed": before["events_sha256"] != after["events_sha256"],
        "old_background_references_before": before["background_references_outside_header"],
        "background_references_after": after["background_references_outside_header"],
        "old_background_still_referenced": before["background"] != after["background"] and before["background"] in after["picture_references"],
        "picture_references_added": sorted(set(after["picture_references"]) - set(before["picture_references"])),
        "picture_references_removed": sorted(set(before["picture_references"]) - set(after["picture_references"])),
        "unverified": after["unverified"],
    }

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("before", type=Path)
    p.add_argument("after", type=Path)
    p.add_argument("--wallpaper-only", action="store_true")
    a = p.parse_args()
    report = compare(json.loads(a.before.read_text()), json.loads(a.after.read_text()))
    print(json.dumps(report, indent=2))
    if a.wallpaper_only and any(report[k] for k in ("page_inventory_changed", "components_added", "components_removed", "components_changed", "events_changed", "old_background_still_referenced")):
        raise SystemExit("Unexpected change or stale wallpaper reference")
