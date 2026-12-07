#!/usr/bin/env python3
"""Fail-closed provenance check and native Nextion visual review generator.

Two independent checks:
  - The actual artwork loaded by the Anime generator is the owner-approved
    version pinned in the reference manifest, not an earlier convenient image.
  - Actual re-extracted HMI native screenshots are compared to that reference,
    with a review artifact. No numeric similarity score can grant user approval.

A green CI never authorizes HMI/TFT commit/push; candidate workflows are READ-ONLY.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
from PIL import Image, ImageChops, ImageDraw, ImageStat

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / "nextion/skins/ANIM_APPROVED_REFERENCE.json"
GENERATOR = ROOT / "nextion/scripts/build_anim_candidate.py"
WORKFLOWS = (
    ROOT / ".github/workflows/nextion-dual-home-candidate.yml",
    ROOT / ".github/workflows/nextion-anim-candidate.yml",
)
REGIONS = {
    "bandeau_et_logo": (0, 0, 800, 42),
    "bassin_ph_orp": (0, 42, 800, 195),
    "pression_doseuses_filtration_pac_compteur": (0, 195, 800, 379),
    "boutons_bas": (0, 379, 800, 480),
}


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def validate_source(root: Path = ROOT, manifest: dict | None = None) -> tuple[dict, Path]:
    """Enforce exact reference SHA, actual generator path, screen dimensions."""
    if manifest is None:
        manifest = json.loads((root / "nextion/skins/ANIM_APPROVED_REFERENCE.json").read_text(
            encoding="utf-8"))
    if manifest["schema"] != 1 or manifest["skin"] != "Anime":
        raise RuntimeError("Unknown approved Anime graphic reference")
    if manifest["page"] != "pageHomeAnim" or (manifest["width"], manifest["height"]) != (800, 480):
        raise RuntimeError("Approved reference has wrong page or screen resolution")
    source = manifest["working_artwork"]
    rel = Path(source["path"])
    if rel.is_absolute() or ".." in rel.parts:
        raise RuntimeError("Approved artwork path escapes repository")
    path = root / rel
    if not path.is_file():
        raise FileNotFoundError(f"APPROVED ARTWORK MISSING: {rel}. Never fall back to old wallpaper")
    actual_sha = digest(path)
    if actual_sha != source["sha256"]:
        raise RuntimeError(
            f"APPROVED ARTWORK CHANGED: {rel}: SHA={actual_sha}; expected={source['sha256']}")
    with Image.open(path) as artwork:
        if artwork.size != (800, 480):
            raise RuntimeError(f"Approved artwork wrong size: {artwork.size}")
        artwork.load()
    code = (root / "nextion/scripts/build_anim_candidate.py").read_text(encoding="utf-8")
    selector = re.search(r'(?m)^ARTWORK = ROOT / "([^"]+)"\s*$', code)
    if selector is None or selector.group(1) != source["path"]:
        raise RuntimeError(
            "GENERATOR USES OLD/UNKNOWN IMAGE, not the owner-approved reference. "
            f"Expected ARTWORK = ROOT / {source['path']!r}; got "
            f"{None if selector is None else selector.group(1)!r}")
    # Original exact PNG is the independent visual authority, even when the
    # compact working AVIF is a lossy copy. Never claim these SHA values match.
    ref = manifest["owner_approved_reference"]
    if not re.fullmatch(r"[a-f0-9]{64}", ref["sha256"]) or not ref["filename"].endswith(".png"):
        raise RuntimeError("Missing canonical owner-approved PNG identity")
    return manifest, path


def verify_read_only_workflows(root: Path = ROOT) -> None:
    for rel in (".github/workflows/nextion-dual-home-candidate.yml",
                ".github/workflows/nextion-anim-candidate.yml"):
        source = (root / rel).read_text(encoding="utf-8")
        if not re.search(r"(?m)^\s+contents:\s+read\s*$", source):
            raise RuntimeError(f"Workflow has Git write permission: {rel}")
        for line in source.splitlines():
            stripped = line.lstrip()
            if stripped.startswith("#"):
                continue
            if re.search(r"\bgit\s+(?:push|commit|tag)\b", stripped):
                raise RuntimeError(f"Forbidden automatic Git publication in {rel}: {line}")
    print("PASS: Anime candidate workflows are read-only and have no automatic Git publication")


def write_review(source: Path, native: Path, out: Path, meta: dict) -> None:
    if not native.is_file():
        raise FileNotFoundError(native)
    with Image.open(source) as a, Image.open(native) as n:
        ref, render = a.convert("RGB"), n.convert("RGB")
    if ref.size != (800, 480) or render.size != (800, 480):
        raise RuntimeError(f"Wrong native/review dimensions: {ref.size} / {render.size}")
    out.mkdir(parents=True, exist_ok=True)
    margin = 14
    canvas = Image.new("RGB", (800 * 2 + margin * 3, 480 + 64), (9, 24, 45))
    canvas.paste(ref, (margin, 45))
    canvas.paste(render, (800 + margin * 2, 45))
    d = ImageDraw.Draw(canvas)
    d.text((margin, 15), "REFERENCE APPROUVEE : source graphique", fill="white")
    d.text((800 + margin * 2, 15), "CAPTURE NATIVE DU HMI REEXTRAIT (A VERIFIER)", fill="white")
    canvas_path = out / "reference-gauche-vs-hmi-natif.png"
    canvas.save(canvas_path)
    metrics = {}
    for name, box in REGIONS.items():
        diff = ImageChops.difference(ref.crop(box), render.crop(box))
        stat = ImageStat.Stat(diff)
        metrics[name] = {
            "mean_absolute_difference_rgb": round(sum(stat.mean) / 3, 2),
            "pixels_with_any_change": sum(
                1 for p in diff.get_flattened_data() if max(p) > 20
            ),
            "pixel_count": (box[2] - box[0]) * (box[3] - box[1]),
        }
    report = {
        "visual_approval": "REQUIRES_OWNER_REVIEW",
        "autocommit_allowed": False,
        "message": "Une CI verte, un contrôle des pixels et la simulation ne valent pas approbation visuelle",
        "source_artwork": str(source.relative_to(ROOT)),
        "artwork_sha256": digest(source),
        "canonical_owner_reference_png": meta["owner_approved_reference"],
        "native_screenshot": native.name,
        "native_sha256": digest(native),
        "comparison_image": canvas_path.name,
        "regions": metrics,
    }
    (out / "visual-review.json").write_text(
        json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"REVIEW REQUIRED: {canvas_path}")
    print("No HMI/TFT automatic commit is permitted by this comparison.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["check-source", "review", "check-no-publish"])
    parser.add_argument("--native", type=Path)
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    if args.command == "check-no-publish":
        verify_read_only_workflows()
        return
    config, artwork = validate_source()
    verify_read_only_workflows()
    print(f"PASS: approved Anime source: {artwork.relative_to(ROOT)} SHA={digest(artwork)}")
    if args.command == "review":
        if args.native is None or args.out is None:
            parser.error("review needs --native and --out")
        write_review(artwork, args.native, args.out, config)


if __name__ == "__main__":
    main()
