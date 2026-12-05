"""Read-only validation of the approved Anim wallpaper and extracted HMI image."""
import argparse
import hashlib
import json
from pathlib import Path
from PIL import Image, ImageChops

from hmi_geometry import validate_rect, validate_touch, validate_frame_geometry, gauge_angle, needle_tip
import math

ROOT = Path(__file__).resolve().parents[2]

def native_background(source, page):
    """Return the exact registered PNG, never a composite preview."""
    import tomllib
    source = Path(source)
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    if page not in app["pages"]:
        raise ValueError("Page inconnue")
    header = tomllib.loads((source / "pages" / (page + ".page.toml")).read_text(encoding="utf-8"))["page"]
    pic = header.get("pic")
    if pic is None:
        return None
    if pic not in app.get("pictures", []):
        raise ValueError("Fond non enregistré")
    path = source / "pictures" / (pic + ".png")
    # Existing native resources can be smaller than the page. Do not resize.
    with Image.open(path) as im:
        if im.format != "PNG":
            raise ValueError("Ressource de fond non PNG")
        im.verify()
    return path


def check_native_png(path, size):
    path = Path(path)
    with Image.open(path) as im:
        if im.format != "PNG" or im.size != tuple(size):
            raise ValueError("PNG ou résolution native invalide")
        im.verify()
    return hashlib.sha256(path.read_bytes()).hexdigest()


def lock_background(path, size, page, model, approved_sha):
    digest = check_native_png(path, size)
    if digest != approved_sha:
        raise ValueError("SHA-256 du PNG approuvé différent")
    return dict(status="owner-approved", page=page, model=model,
                width=size[0], height=size[1], path=str(path), sha256=digest)


def read_wallpaper_lock(lock_path):
    """Consume the phase-two approval without asking the owner again."""
    lock_path = Path(lock_path)
    lock = json.loads(lock_path.read_text(encoding="utf-8"))
    if lock["status"] != "owner-approved":
        raise ValueError("Fond non approuvé")
    path = lock_path.parent / "approved-wallpaper.png"
    if check_native_png(path, (lock["width"], lock["height"])) != lock["sha256"]:
        raise ValueError("Fond approuvé modifié")
    return path, lock


def validate(root, extracted=None, layout=None, staged_source=None, rebuilt_source=None, wallpaper_lock=None):
    checks = {}
    def check(name, fn):
        try:
            fn()
            checks[name] = {"status": "OK"}
        except Exception as exc:
            checks[name] = {"status": "FAIL", "detail": str(exc)}
    def require(condition, message):
        if not condition:
            raise ValueError(message)
    def wallpaper():
        if wallpaper_lock is not None:
            path, lock = read_wallpaper_lock(wallpaper_lock)
            with Image.open(path) as im:
                return im.convert("RGB")
        lock = json.loads((root / "nextion/skins/ANIM_APPROVED_REFERENCE.json").read_text(encoding="utf-8"))["final_native_wallpaper"]
        require(lock["status"] == "owner-approved", "Wallpaper not approved")
        require(lock["page"] == "pageHomeAnim", "Wrong page")
        require((lock["width"], lock["height"]) == (800, 480), "Wrong locked dimensions")
        path = (root / lock["path"]).resolve()
        require(path.is_relative_to((root / "nextion/skins").resolve()), "Invalid wallpaper path")
        require(path.suffix.lower() == ".png", "Expected PNG")
        require(check_native_png(path, (lock["width"], lock["height"])) == lock["sha256"], "SHA-256 mismatch")
        with Image.open(path) as im:
            require(im.format == "PNG" and im.size == (800, 480), "Invalid native PNG")
            return im.convert("RGB")
    check("approved_wallpaper", wallpaper)
    if extracted is not None:
        def compare():
            expected = wallpaper()
            with Image.open(extracted) as actual:
                require(actual.size == expected.size, "Extracted image size mismatch")
                require(ImageChops.difference(expected, actual.convert("RGB")).getbbox() is None, "Extracted pixels differ")
        check("extracted_wallpaper", compare)
    else:
        checks["extracted_wallpaper"] = {"status": "SKIP"}
    if layout is not None:
        def load():
            data = json.loads(Path(layout).read_text(encoding="utf-8"))
            require(data["width"] == 800 and data["height"] == 480, "Wrong layout dimensions")
            lock = read_wallpaper_lock(wallpaper_lock)[1] if wallpaper_lock is not None else json.loads((root / "nextion/skins/ANIM_APPROVED_REFERENCE.json").read_text(encoding="utf-8"))["final_native_wallpaper"]
            require(data["wallpaper_sha256"] == lock["sha256"], "Layout belongs to another wallpaper")
            return data
        def components():
            items = load()["components"]
            require(bool(items), "No components")
            names = set()
            for item in items:
                require(item["name"] not in names, "Duplicate component")
                names.add(item["name"])
                validate_rect(item["rect"], 800, 480)
        def touches():
            items = load()["touch_zones"]
            require(bool(items), "No touch zones")
            for item in items:
                validate_touch(item["button"], item["touch"], 800, 480)
        def animations():
            items = load()["animations"]
            require(bool(items), "No animations")
            for item in items:
                validate_frame_geometry(item["frames"])
        def gauges():
            items = load()["gauges"]
            require(len(items) == 3 and {g["name"] for g in items} == {"ph", "orp", "pressure"}, "Expected three gauges")
            for g in items:
                lo, hi = g["minimum"], g["maximum"]
                samples = g["samples"]
                require(hi > lo, "Invalid gauge range")
                required_values = [lo + (hi-lo)*i/4 for i in range(5)]
                graduations = g["graduations"]
                thresholds = g["thresholds"]
                require(isinstance(graduations, list) and len(graduations) >= 2, "Missing measured graduations")
                require(isinstance(thresholds, list), "Missing threshold inventory")
                require(all(math.isfinite(v) and lo <= v <= hi for v in graduations + thresholds), "Graduation or threshold outside range")
                required_values.extend(graduations)
                required_values.extend(thresholds)
                for value in required_values:
                    require(any(math.isclose(s["value"], value, abs_tol=1e-8) for s in samples),
                            f"Missing measured needle position: {g['name']} at {value}")
                for sample in samples:
                    value = sample["value"]
                    require(math.isfinite(value) and lo <= value <= hi, "Invalid sample value")
                    angle = gauge_angle(value, lo, hi, g["start_angle"], g["sweep"])
                    tip = needle_tip(g["center"], g["radius"], angle)
                    require(math.dist(tip, sample["tip"]) <= 1, f"Needle mismatch: {g['name']} at {value}")
        for name, fn in (("layout_binding", load), ("components", components), ("touch_zones", touches), ("animations", animations), ("gauges", gauges)):
            check(name, fn)
    if staged_source is not None or rebuilt_source is not None:
        def roundtrip():
            require(staged_source is not None and rebuilt_source is not None, "Both source trees required")
            require(Path(staged_source).is_dir() and Path(rebuilt_source).is_dir(), "Missing source tree")
            require(all((Path(p) / "app.toml").is_file() for p in (staged_source, rebuilt_source)), "Missing app.toml")
            from hmi_reference_preview import compare
            compare(Path(staged_source), Path(rebuilt_source), canonical_text_center_defaults=True)
        check("hmi_roundtrip", roundtrip)
    for name in ("components", "touch_zones", "animations", "gauges", "hmi_roundtrip", "tft_models", "ota_promotion"):
        checks.setdefault(name, {"status": "SKIP", "detail": "No validation evidence supplied"})
    return checks

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--wallpaper-lock", type=Path)
    parser.add_argument("--extracted", type=Path)
    parser.add_argument("--layout", type=Path)
    parser.add_argument("--staged-source", type=Path)
    parser.add_argument("--rebuilt-source", type=Path)
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--require-complete", action="store_true")
    parser.add_argument("--phase", choices=("wallpaper", "source", "hmi", "tft", "promotion"), default="promotion")
    args = parser.parse_args()
    checks = validate(args.root, args.extracted, args.layout, args.staged_source, args.rebuilt_source, args.wallpaper_lock)
    if args.json:
        print(json.dumps(checks, indent=2))
    else:
        for name, result in checks.items():
            print(f"{result['status']:4} {name} {result.get('detail', '')}")
    required = {"approved_wallpaper"}
    if args.phase == "wallpaper":
        required.add("extracted_wallpaper")
    if args.phase != "wallpaper":
        required.update(("components", "touch_zones", "animations", "gauges"))
    if args.phase in ("hmi", "tft", "promotion"):
        required.update(("extracted_wallpaper", "hmi_roundtrip"))
    if args.phase in ("tft", "promotion"):
        required.add("tft_models")
    if args.phase == "promotion":
        required.add("ota_promotion")
    return int(any(c["status"] == "FAIL" or (args.require_complete and name in required and c["status"] != "OK") for name, c in checks.items()))

if __name__ == "__main__":
    raise SystemExit(main())
