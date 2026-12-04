#!/usr/bin/env python3
"""Install the EXACT owner-approved 800x480 PNG without recompression.

This intentionally does not commit HMI/TFT binaries or promote an OTA release.
Use against the *current* feature branch after placing the original PNG locally:

  python nextion/scripts/install_approved_left_png.py approved_final_anim_800.png

It copies the exact original bytes, updates every source-of-truth path and SHA
and removes the obsolete AVIF. It fails without touching the repository if
the supplied PNG differs from the owner's already recorded SHA-256.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MANIFEST_PATH = ROOT / "nextion/skins/ANIM_APPROVED_REFERENCE.json"
NEW_REL = "nextion/skins/anim-approved-20261204.png"
OLD_REL = "nextion/skins/anim-approved-20261204.avif"
NEW = ROOT / NEW_REL
OLD = ROOT / OLD_REL

PATCH = {
    "nextion/scripts/build_anim_candidate.py": [
        (f'ARTWORK = ROOT / "{OLD_REL}"', f'ARTWORK = ROOT / "{NEW_REL}"'),
    ],
    "nextion/scripts/test_nextion_anim_candidate.py": [
        (f'"{OLD_REL}"', f'"{NEW_REL}"'),
    ],
    ".github/workflows/nextion-dual-home-candidate.yml": [
        (
            f'shutil.copyfile("{OLD_REL}",review/"approved-artwork.avif")',
            f'shutil.copyfile("{NEW_REL}",review/"approved-artwork.png")',
        ),
    ],
}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def validate_png(data: bytes, expected_hash: str) -> None:
    if sha256(data) != expected_hash:
        raise RuntimeError(
            "REFUS: ce n'est pas le PNG ORIGINAL approuvé. "
            f"SHA256 reçu={sha256(data)} attendu={expected_hash}"
        )
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise RuntimeError("REFUS: l'image fournie n'est pas un PNG")
    import io
    from PIL import Image
    with Image.open(io.BytesIO(data)) as im:
        if im.size != (800,480) or im.format != "PNG":
            raise RuntimeError(f"REFUS: format/résolution incorrects : {im.size} {im.format}")
        im.verify()


def main() -> None:
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("original_png",type=Path,help="fichier PNG ORIGINAL approuvé, sans réencodage")
    args=ap.parse_args()
    manifest=json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))
    data=args.original_png.read_bytes()
    expected=manifest["owner_approved_reference"]["sha256"]
    validate_png(data,expected)
    original_path=manifest["working_artwork"]["path"]
    if original_path not in (OLD_REL,NEW_REL):
        raise RuntimeError("Référence de travail inconnue; fusion manuelle exigée")
    changes={}
    for path, replacements in PATCH.items():
        current=(ROOT/path).read_text(encoding="utf-8")
        for before,after in replacements:
            expected_count=2 if path.endswith("test_nextion_anim_candidate.py") else 1
            if current.count(before)!=expected_count:
                if current.count(after)==expected_count and original_path==NEW_REL:
                    continue
                raise RuntimeError(
                    f"Source inattendue dans {path}: "
                    f"{current.count(before)} occurrences de {before}, "
                    f"{expected_count} attendues")
            current=current.replace(before,after)
        changes[path]=current
    manifest["working_artwork"]={
        "path":NEW_REL,
        "sha256":expected,
        "note":"Original approuvé 800×480 PNG sans perte; bytes et SHA-256 inchangés",
    }
    changes[str(MANIFEST_PATH.relative_to(ROOT))]=(
        json.dumps(manifest,ensure_ascii=False,indent=2)+"\n"
    )
    if NEW.exists() and sha256(NEW.read_bytes())!=expected:
        raise RuntimeError("Un PNG différent existe déjà; ne pas écraser")
    # All preconditions have been checked. Write the EXACT bytes only once.
    NEW.write_bytes(data)
    for path,text in changes.items():
        (ROOT/path).write_text(text,encoding="utf-8")
    if OLD.exists():
        OLD.unlink()
    print("PASS: PNG original copié bit pour bit, résolution 800×480")
    print(f"PASS: SHA-256 = {expected}")
    print("PASS: générateur, manifest, tests et workflow source synchronisés")
    print("IMPORTANT: aucun commit HMI/TFT/OTA n'a été publié")
    print(f"git add {NEW_REL} {OLD_REL} " + " ".join(changes))
    print("python nextion/scripts/visual_reference_gate.py check-source")
    print("python nextion/scripts/test_nextion_immutable_wallpaper.py")


if __name__=="__main__":
    main()
