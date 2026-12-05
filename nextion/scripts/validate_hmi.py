"""Read-only validation of the approved Anim wallpaper and extracted HMI image."""
import argparse
import hashlib
import json
from pathlib import Path
from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[2]

def validate(root, extracted=None):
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
        lock = json.loads((root / "nextion/skins/ANIM_APPROVED_REFERENCE.json").read_text(encoding="utf-8"))["final_native_wallpaper"]
        require(lock["status"] == "owner-approved", "Wallpaper not approved")
        require(lock["page"] == "pageHomeAnim", "Wrong page")
        require((lock["width"], lock["height"]) == (800, 480), "Wrong locked dimensions")
        path = (root / lock["path"]).resolve()
        require(path.is_relative_to((root / "nextion/skins").resolve()), "Invalid wallpaper path")
        require(path.suffix.lower() == ".png", "Expected PNG")
        require(hashlib.sha256(path.read_bytes()).hexdigest() == lock["sha256"], "SHA-256 mismatch")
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
    for name in ("components", "touch_zones", "animations", "gauges", "hmi_roundtrip", "tft_models", "ota_promotion"):
        checks[name] = {"status": "SKIP", "detail": "Not implemented in this validator"}
    return checks

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--extracted", type=Path)
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--require-complete", action="store_true")
    args = parser.parse_args()
    checks = validate(args.root, args.extracted)
    if args.json:
        print(json.dumps(checks, indent=2))
    else:
        for name, result in checks.items():
            print(f"{result['status']:4} {name} {result.get('detail', '')}")
    return int(any(c["status"] == "FAIL" or (args.require_complete and c["status"] != "OK") for c in checks.values()))

if __name__ == "__main__":
    raise SystemExit(main())
