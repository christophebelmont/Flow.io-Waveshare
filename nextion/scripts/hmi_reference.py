#!/usr/bin/env python3
"""HMI is the single Nextion project of record.

Official six-phase procedure: nextion/PROCEDURE_FABRICATION_HMI_TFT.md.
Use prepare, wallpaper, design/plan-review/finish-design, fabricate/runtime,
verify-tft, then prepare-update or publish-release. User approval of a changed background and actual visual/runtime review of
the final HMI remain mandatory; exact HMI approval is then automatic. Experimental
outputs stay isolated; this script never flashes hardware.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Optional

import auto_nextion_sync as tracking
import build_nextion_800x480 as large
import run_nextion as legacy

ROOT = Path(__file__).resolve().parents[2]
VERSION = tracking.VERSION
SMALL = tracking.MODELS[0]
BIG = tracking.MODELS[1]
MODEL_SET = (SMALL, BIG)
ALL_TFT = (SMALL, BIG, "NX8048P070_011")
EDIT_ROOT = ROOT / ".pio/nextion-hmi-edit"
NEXTION_PREVIEW = ROOT / "nextion/scripts/hmi_reference_preview.py"


@dataclass
class Candidate:
    model: str
    official_hmi: Path
    original_sha: str
    source: Path
    compiled_hmi: Path
    tft: Path
    update_source: bool
    promote_hmi: bool


def run(*arguments: object, log_file=None) -> None:
    argv = [str(x) for x in arguments]
    verbose = os.environ.get("NEXTION_VERBOSE") == "1"
    if log_file is None:
        directory = ROOT / ".pio/nextion-logs"
        directory.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile(prefix="command-", suffix=".log", dir=directory, delete=False) as handle:
            log_file = Path(handle.name)
    log_file = Path(log_file)
    try:
        env = dict(os.environ, PYTHONWARNINGS="default")
        with log_file.open("a", encoding="utf-8") as log:
            log.write("\n$ " + " ".join(argv) + "\n")
            log.flush()
            offset = log.tell()
            subprocess.run(argv, cwd=ROOT, check=True, stdout=log, stderr=subprocess.STDOUT, env=env)
        with log_file.open("r", encoding="utf-8", errors="replace") as log:
            log.seek(offset)
            output = log.read()
        if verbose:
            print(output, end="", flush=True)
        if "DeprecationWarning:" in output:
            raise RuntimeError(f"Dépréciation Python à corriger : {log_file}")
    except FileNotFoundError as error:
        raise RuntimeError(
            f"ÉTAPE EXTERNE : outil introuvable ({argv[0]}). "
            "Vérifier l'environnement nxwright/PlatformIO puis relancer.") from error
    except subprocess.CalledProcessError as error:
        if log_file.is_file():
            with log_file.open('rb') as log:
                log.seek(max(0, log_file.stat().st_size - 8192))
                tail = log.read().decode('utf-8', errors='replace').splitlines()[-25:]
            print('\n'.join(tail), file=sys.stderr, flush=True)
        exe = Path(argv[0]).name.lower()
        command = argv[1] if len(argv) > 1 else ""
        if "nxwright" in exe:
            guidance = ("HMI/extraction/compilation nxwright en erreur : "
                        "vérifier le HMI, ses pages, images et événements.")
        elif "python" in exe and "preview" in " ".join(argv):
            guidance = ("La reconstruction ou une simulation graphique du HMI "
                        "ne correspond pas à sa décomposition.")
        elif "python" in exe and "build_nextion_800x480" in " ".join(argv):
            guidance = ("Échec des TFT 5 pouces/7 pouces : consulter la vérification "
                        "du modèle et du device ID ci-dessus.")
        else:
            guidance = "Consulter le diagnostic de l'outil juste au-dessus."
        raise RuntimeError(
            f"ÉTAPE EXTERNE ÉCHOUÉE ({command or exe}, code {error.returncode}). "
            + guidance + (f" Journal : {log_file}." if log_file else "")
            + " Aucun push GitHub n'a été exécuté.") from error


def python_in_venv() -> Path:
    return legacy.VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")


def _sha(path: Path) -> str:
    return tracking.sha(path)


def _asset_name(model: str, suffix: str, version: str = VERSION) -> str:
    return f"FlowIO_Nextion_{model}-{version}.{suffix}"


def _snapshot(paths: list[Path], folder: Path) -> dict[Path, Optional[Path]]:
    folder.mkdir(parents=True, exist_ok=True)
    record = {}
    for i, original in enumerate(paths):
        if original.exists():
            copy = folder / str(i)
            if original.is_dir():
                shutil.copytree(original, copy)
            else:
                shutil.copy2(original, copy)
            record[original] = copy
        else:
            record[original] = None
    return record


def _restore(snapshot: dict[Path, Optional[Path]]) -> None:
    for dest, old in reversed(list(snapshot.items())):
        if dest.is_dir():
            shutil.rmtree(dest)
        else:
            dest.unlink(missing_ok=True)
        if old is not None:
            dest.parent.mkdir(parents=True, exist_ok=True)
            if old.is_dir():
                shutil.copytree(old, dest)
            else:
                shutil.copy2(old, dest)


def _paths_to_back_up() -> list[Path]:
    result = []
    for model in MODEL_SET:
        result.extend((tracking.source_path(ROOT, model),
                       tracking.receipt_path(ROOT, model),
                       tracking.hmi_path(ROOT, model)))
    for model in ALL_TFT:
        result.extend((legacy.RELEASE / _asset_name(model, "tft"),
                       ROOT / "binary" / _asset_name(model, "tft")))
    result.append(ROOT / "binary/manifest.json")
    return result


def _check_editable_source(src: Path, nx: Path, *, runner=None) -> None:
    if not (src / "app.toml").is_file():
        raise RuntimeError(f"No editable Nextion source at {src}")
    (runner or run)(nx, "check", src)


def _extract(nx: Path, binary: Path, target: Path, *, runner=None) -> None:
    if not binary.is_file() or binary.stat().st_size < 4096:
        raise RuntimeError(f"Official HMI missing/too small: {binary}")
    (runner or run)(nx, "extract", binary, target)
    if runner is None:
        _check_editable_source(target, nx)
    else:
        _check_editable_source(target, nx, runner=runner)


def _verified_roundtrip(nx: Path, src: Path, output_hmi: Path, model: str,
                        work: Path) -> None:
    """Fail if re-building an extracted HMI loses any page, code or image pixels."""
    run(nx, "build", src, output_hmi)
    recovered = work / "roundtrip-extracted"
    _extract(nx, output_hmi, recovered)
    run(python_in_venv(), NEXTION_PREVIEW, "compare", src, recovered)
    previews = work / "previews"
    run(python_in_venv(), NEXTION_PREVIEW, "preview",
        src, previews, "--model", model)
    print(f"[NEXTION HMI] {model}: reconstructed HMI and all pages verified", flush=True)


def _compile_small(nx: Path, source: Path, output: Path, *, runner=None) -> None:
    invoke = runner or run
    invoke(nx, "compile", source, output, "--download")
    invoke(nx, "tft-read", output)
    if output.stat().st_size < 4096 or output.stat().st_size > 6 * 1024 * 1024:
        raise RuntimeError(f"Unexpected 3.5 TFT size: {output.stat().st_size}")


def _compile_big(nx: Path, source: Path) -> Path:
    """Build both model-specific TFTs from the same authoritative HMI."""
    run(sys.executable, ROOT / "nextion/scripts/build_nextion_800x480.py",
        "--source", source, "--nxwright", nx, "--version", VERSION,
        "--build", "--download", "--ignore-editor-sync")
    path = large.output_dir(VERSION)
    for model in (BIG, ALL_TFT[2]):
        large.validate_tft(path / _asset_name(model, "tft"), model)
    return path


def _candidate(nx: Path, work: Path, model: str, *, editable: Path | None,
               must_sync: bool) -> Candidate:
    official = tracking.hmi_path(ROOT, model)
    starting_digest = _sha(official)
    location = work / model
    location.mkdir(parents=True, exist_ok=True)
    src = location / "extracted"
    if editable is None:
        # Official HMI is ALWAYS extracted before a real compilation.
        _extract(nx, official, src)
        rebuilt = location / _asset_name(model, "HMI")
        promote = False
    else:
        _check_editable_source(editable, nx)
        rebuilt = location / _asset_name(model, "HMI")
        run(nx, "build", editable, rebuilt)
        # Re-extract the ChatGPT-built HMI; the NEXT stage reads its decoded
        # source, never the temporary source pre-normalization.
        _extract(nx, rebuilt, src)
        run(python_in_venv(), NEXTION_PREVIEW, "compare", editable, src)
        promote = True
    verified = location / ("verified-" + _asset_name(model, "HMI"))
    _verified_roundtrip(nx, src, verified, model, location)
    if model == SMALL:
        tft = location / _asset_name(SMALL, "tft")
        _compile_small(nx, src, tft)
    else:
        _compile_big(nx, src)
        tft = large.output_dir(VERSION) / _asset_name(BIG, "tft")
    return Candidate(model=model, official_hmi=official, original_sha=starting_digest,
                     source=src, compiled_hmi=rebuilt, tft=tft,
                     update_source=must_sync or editable is not None,
                     promote_hmi=promote)


def _protect_uncommitted_sources(model: str) -> None:
    """Never overwrite a developer's uncommitted nxwright tree at migration."""
    source = tracking.source_path(ROOT, model)
    relative = source.relative_to(ROOT).as_posix()
    status = subprocess.run(
        ["git", "status", "--porcelain", "--untracked-files=normal", "--", relative],
        cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if status.returncode == 0 and status.stdout.strip():
        raise RuntimeError(
            f"{model}: existing nxwright source has uncommitted changes. "
            f"Preserve them before HMI-first migration: {relative}\\n"
            f"{status.stdout}. No file has been overwritten.")
    # ZIP distributions without Git can still be processed; in that case the
    # tracked tree is always snapshotted for transactional rollback.


def _guard_sources(states: dict[str, str]) -> None:
    for model, state in states.items():
        if state in ("source", "both"):
            raise RuntimeError(
                f"{model}: nxwright scripts/sources have independent modifications "
                f"({state}). HMI is the sole authority: changes made by ChatGPT "
                "must start from 'hmi_reference.py prepare --model ...' and "
                "finish with 'hmi_reference.py apply --model ...'. "
                "No file has been overwritten.")


def _unchanged(states: dict[str, str], force: bool) -> bool:
    # Preserve the fast 0-change path, but only when both official HMI hashes
    # and versioned source receipts agree and all OTA TFT hashes are valid.
    return (not force and all(v == "clean" for v in states.values())
            and legacy._binary_manifest_current())


def _commit_success(candidates: dict[str, Candidate], folder: Path) -> None:
    # Final source and target verification before any tracked file is touched.
    for model, candidate in candidates.items():
        if _sha(candidate.official_hmi) != candidate.original_sha:
            raise RuntimeError(f"{model}: HMI changed during build; aborting publication")
    snapshot = _snapshot(_paths_to_back_up(), folder / "rollback")
    try:
        # Update the *derived* sources from the newly extracted HMI, never
        # the other way round. ChatGPT's explicitly prepared candidate becomes
        # official only after all models have compiled successfully.
        for model, candidate in candidates.items():
            if candidate.promote_hmi:
                legacy.publish_file(candidate.compiled_hmi, candidate.official_hmi)
            if candidate.update_source:
                target = tracking.source_path(ROOT, model)
                if target.exists():
                    shutil.rmtree(target)
                shutil.copytree(candidate.source, target)

        # The user-approved HMI remains unchanged on normal compile. The
        # compiled TFTs are always derived from its native extracted pictures.
        small = candidates[SMALL]
        for model, source in (
            (SMALL, small.tft),
            (BIG, large.output_dir(VERSION) / _asset_name(BIG, "tft")),
            (ALL_TFT[2], large.output_dir(VERSION) / _asset_name(ALL_TFT[2], "tft")),
        ):
            legacy.publish_file(source, legacy.RELEASE / _asset_name(model, "tft"))

        for model, candidate in candidates.items():
            if candidate.update_source or candidate.promote_hmi:
                tracking.write(ROOT, model)

        # Manifest copy and SHA verification is the LAST publication step.
        legacy.refresh_manifest(small.tft, large.output_dir(VERSION))
    except BaseException:
        _restore(snapshot)
        raise


def _publish_github() -> None:
    import nextion_git_publish
    print("[NEXTION GitHub] Vérification et publication de la version validée...", flush=True)
    nextion_git_publish.publish(ROOT, VERSION)


def compile_from_hmi(*, force: bool = False,
                     editable_model: str | None = None,
                     editable_source: Path | None = None,
                     publish: bool = True) -> None:
    if (editable_model is None) != (editable_source is None):
        raise ValueError("Both --model and editable source are required together")
    states = {model: tracking.classify(ROOT, model) for model in MODEL_SET}
    for model, state in states.items():
        print(f"[NEXTION HMI] {model}: {state} (official HMI is authoritative)", flush=True)

    # A user editing the project in Nextion Editor may update the HMI while
    # the older nxwright tree is unchanged. Standalone nxwright edits require
    # the explicit HMI-first preparation/apply workflow.
    if editable_model is None:
        _guard_sources(states)
        for model, state in states.items():
            if state == "bootstrap":
                _protect_uncommitted_sources(model)
    else:
        if editable_model not in MODEL_SET:
            raise ValueError(f"Invalid model: {editable_model}")
        if states[editable_model] in ("hmi", "both"):
            raise RuntimeError("HMI changed since the edit workspace was prepared")
        # A ChatGPT edit workspace is intentional, but never silently overwrite
        # unrelated changes made to the versioned source directory.
        if states[editable_model] == "source":
            _protect_uncommitted_sources(editable_model)
        for model in MODEL_SET:
            if model != editable_model:
                _guard_sources({model: states[model]})

    if editable_model is None and _unchanged(states, force):
        print("[NEXTION HMI] No changes: validated HMI/TFT manifest, no compile needed.",
              flush=True)
        # Re-attempt a GitHub commit left local by an earlier network/auth error.
        if publish:
            _publish_github()
        return
    nx = legacy.nxwright_path()
    (ROOT / ".pio").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="nextion-hmi-first-", dir=ROOT / ".pio") as temp:
        folder = Path(temp)
        candidates = {}
        for model in MODEL_SET:
            source = editable_source if model == editable_model else None
            candidates[model] = _candidate(
                nx, folder, model, editable=source,
                must_sync=states[model] in ("hmi", "bootstrap"))
        _commit_success(candidates, folder)
        # Keep the actual HMI-derived, per-page simulated PNGs for developers.
        # These are ignored build artifacts, not replacement source artwork.
        for model in MODEL_SET:
            previews = folder / model / "previews"
            destination = ROOT / ".pio/nextion-output" / model / VERSION / "hmi-master-pages"
            if destination.exists():
                shutil.rmtree(destination)
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copytree(previews, destination)
            print(f"[NEXTION HMI] {model}: native previews at {destination}", flush=True)
    print("[NEXTION HMI] VALIDATION LOCALE RÉUSSIE : HMI, nxwright, trois TFTs "
          "et manifeste OTA cohérents.", flush=True)
    if publish:
        _publish_github()


def missing_choice(kind, name):
    print(f"{kind} inexistant : {name}")
    while True:
        choice = input("Corriger (c), créer (n), annuler (a) : ").strip().lower()
        if choice in ("c", "n", "a"):
            return choice


def manufacturing_master(model):
    """The versioned native HMI is the single authoritative master."""
    return tracking.hmi_path(ROOT, model)


def select_master(model=None, hmi=None):
    masters = {m: tracking.hmi_path(ROOT, m) for m in MODEL_SET}
    while True:
        if hmi is None:
            if model is not None:
                hmi = masters[model].name
            else:
                print("HMI disponibles : " + ", ".join(p.name for p in masters.values()))
                hmi = input("Nom du HMI à modifier : ").strip()
        matches = [m for m, p in masters.items() if p.name == hmi and manufacturing_master(m).is_file()]
        if matches:
            if model is not None and model != matches[0]:
                raise ValueError("HMI incompatible avec --model")
            return matches[0], hmi, False
        choice = missing_choice("HMI", hmi)
        if choice == "a":
            raise ValueError("Préparation annulée")
        if choice == "n":
            if Path(hmi).name != hmi or not hmi.lower().endswith(".hmi") or "/" in hmi or "\\" in hmi:
                raise ValueError("Nom HMI invalide")
            return model, hmi, True
        model, hmi = None, None


def select_page(names, page=None):
    import re
    while True:
        if page is None:
            print("Pages disponibles : " + ", ".join(names))
            page = input("Nom de la page à modifier : ").strip()
        if page in names:
            return page, False
        choice = missing_choice("Page", page)
        if choice == "a":
            raise ValueError("Préparation annulée")
        if choice == "n":
            if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]{0,13}", page):
                raise ValueError("Nom de page Nextion invalide")
            return page, True
        page = None


def prepare_creation(model, hmi, page):
    import re
    if model is None:
        model = input("Modèle Nextion (" + ", ".join(MODEL_SET) + ") : ").strip()
    if model not in MODEL_SET:
        raise ValueError("Modèle HMI inconnu")
    version = input("Version du nouveau HMI : ").strip()
    if not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("Version invalide")
    if page is None:
        page = input("Nom de la page à créer : ").strip()
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]{0,13}", page):
        raise ValueError("Nom de page Nextion invalide")
    dest = EDIT_ROOT / "new" / hmi
    dest.mkdir(parents=True, exist_ok=False)
    plan = {"format": 1, "hmi": hmi, "model": model, "version": version,
            "resolution": [480, 320] if model == SMALL else [800, 480],
            "page": page, "create_hmi": True, "create_page": True,
            "page_index": None, "status": "CREATION_PLANNED"}
    (dest / "origin.json").write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8")


def prepare(model=None, *, hmi=None, page=None):
    model, hmi, create = select_master(model, hmi)
    if create:
        prepare_creation(model, hmi, page)
        return
    official = manufacturing_master(model)
    dest = EDIT_ROOT / model
    if dest.exists():
        existing = json.loads((dest / "origin.json").read_text(encoding="utf-8"))
        inventory = json.loads((dest / "inventory.json").read_text(encoding="utf-8"))
        valid = (existing.get("hmi_sha256") == _sha(official)
                 and existing.get("model") == model
                 and existing.get("hmi") == official.name
                 and (page is None or page == existing.get("page"))
                 and inventory.get("source_files") == source_fingerprints(dest / "source"))
        if valid:
            print(f"[NEXTION HMI] Extraction vérifiée réutilisée : {dest / 'source'}")
            return
        raise RuntimeError(f"Existing nxwright edit workspace preserved: {dest}")
    nx = legacy.nxwright_path()
    dest.parent.mkdir(parents=True, exist_ok=True)
    try:
        from audit_anim_extraction import inventory, page_names
        from extract_hmi_cached import extract
        before = _sha(official)
        extract(official, dest / "source", nx, str(nx),
                EDIT_ROOT / "cache" / (model + ".json"))
        names = page_names(dest / "source")
        page, create_page = select_page(names, page)
        report = inventory(dest / "source", selected=[names[0] if create_page else page], master=official)
        if create_page:
            report["pages"] = []
            report["selected_pages"] = [page]
            report["new_page_index"] = len(names)
        if _sha(official) != before:
            raise RuntimeError("HMI modifié pendant la préparation")
        report["source_files"] = source_fingerprints(dest / "source")
        (dest / "inventory.json").write_text(json.dumps(report, indent=2, default=str) + "\n", encoding="utf-8")
        metadata = {"format": 1, "model": model, "hmi_sha256": before,
                    "page": page, "hmi": official.name, "create_page": create_page,
                    "page_index": len(names) if create_page else names.index(page)}
        (dest / "origin.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    except BaseException:
        shutil.rmtree(dest, ignore_errors=True)
        raise
    print(f"[NEXTION HMI] Extraction : {dest / 'source'} ; page {page}, {len(names)} pages")


def source_fingerprints(source):
    """Use the same inventory primitive as the verified extraction cache."""
    from hmi_build_cache import inventory
    source = Path(source).resolve()
    return inventory(source, sorted(p for p in source.rglob("*") if p.is_file()))


def edit_workspace(model, hmi=None):
    if model not in MODEL_SET:
        raise ValueError("Modèle HMI invalide")
    if hmi and (Path(hmi).name != hmi or "/" in hmi or chr(92) in hmi):
        raise ValueError("Nom HMI invalide")
    new_dest = EDIT_ROOT / "new" / hmi if hmi else None
    dest = new_dest if new_dest and new_dest.is_dir() else EDIT_ROOT / model
    origin = json.loads((dest / "origin.json").read_text(encoding="utf-8"))
    if origin["model"] != model or (hmi and origin.get("hmi") != hmi):
        raise ValueError("HMI ou modèle différent de la phase 1")
    return dest, origin


def picture_reference_paths(source, name):
    """Native explicit and literal-ID references; computed IDs need review."""
    from nxwright.source.resource_removal import resource_uses
    _, _, uses = resource_uses(source, "picture", name)
    return {use.path.replace(chr(92), "/") for use in uses if use.of == "itself"}


def picture_used_only_on_page(source, name, page):
    paths = picture_reference_paths(source, name)
    return bool(paths) and paths <= {f"pages/{page}.page.toml", f"pages/{page}.nx"}


def import_picture(nx, source, picture, *, replace_name=None):
    """Replace an exclusively owned picture in place, or reuse/import one."""
    from nxwright.source.source_folder import read_app
    from hmi_build_cache import digest
    old = read_app(source)
    pictures = old.get("pictures", [])
    expected = digest(picture)
    if replace_name is not None:
        if replace_name not in pictures:
            raise ValueError("Image à remplacer non enregistrée")
        run(nx, "replace", source, "picture", replace_name, picture)
        if read_app(source) != old or digest(source / "pictures" / (replace_name + ".png")) != expected:
            raise RuntimeError("Remplacement du PNG ou registre incohérent")
        return replace_name
    for name in pictures:
        existing = source / "pictures" / (name + ".png")
        if existing.is_file() and digest(existing) == expected:
            return name
    # The native importer appends a resource, never replaces one.
    # Use a free deterministic name (also on case-insensitive Windows).
    occupied = {name.casefold() for name in pictures}
    folder = source / "pictures"
    if folder.exists():
        occupied.update(p.stem.casefold() for p in folder.iterdir())
    number = len(pictures)
    while f"picture-{number:04}" in occupied:
        number += 1
    name = f"picture-{number:04}"
    with tempfile.TemporaryDirectory() as tmp:
        asset = Path(tmp) / (name + ".png")
        shutil.copyfile(picture, asset)
        run(nx, "picture", source, asset)
    actual = read_app(source)
    if actual != dict(old, pictures=pictures + [name]):
        raise RuntimeError("NXWright a modifié le registre des ressources hors périmètre")
    if digest(folder / (name + ".png")) != expected:
        raise RuntimeError("PNG importé différent du fond verrouillé")
    return name


def prepare_design(model, *, hmi=None, nx=None):
    """Phase 3.1: create a separate working tree using the locked background."""
    import tomllib
    from validate_hmi import read_wallpaper_lock, native_background
    from nxwright.source.page_source import page_file_text
    from nxwright.source.source_folder import read_app
    dest, origin = edit_workspace(model, hmi)
    approved, lock = read_wallpaper_lock(dest / "wallpaper.json")
    page = origin["page"]
    size = [480, 320] if model == SMALL else [800, 480]
    if (lock["model"], lock["page"], [lock["width"], lock["height"]]) != (model, page, size):
        raise ValueError("Verrou incompatible avec la phase 1")
    output = dest / "design"
    if not (dest / "request-plan.json").is_file():
        raise ValueError("Verrouiller la demande avant la conception")
    plan_sha = _sha(dest / "request-plan.json")
    if output.exists():
        raise FileExistsError(f"Conception existante préservée : {output}")
    nx = nx or shutil.which("nxwright") or legacy.nxwright_path()
    new_hmi = origin.get("create_hmi", False)
    if not new_hmi:
        official = manufacturing_master(model)
        if origin["hmi_sha256"] != _sha(official):
            raise RuntimeError("HMI maître modifié depuis la phase 1")
        initial = dest / "source"
        inventory = json.loads((dest / "inventory.json").read_text(encoding="utf-8"))
        if source_fingerprints(initial) != inventory.get("source_files"):
            raise RuntimeError("Extraction de phase 1 modifiée ou non vérifiée")
    with tempfile.TemporaryDirectory(prefix=".design-", dir=dest) as tmp:
        work = Path(tmp) / "source"
        if new_hmi:
            screen = model.split("_", 1)[0]
            rotation = 90 if model == SMALL else 0
            run(nx, "new", work, "--screen", screen, "--rotation", rotation,
                "--encoding", "iso-8859-15", "--language", "nextion",
                "--name", Path(origin["hmi"]).stem)
            if page != "page0":
                run(nx, "rename", work, "page", "page0", page)
            expected_pages = [page]
        else:
            shutil.copytree(initial, work)
            expected_pages = list(inventory["page_names"])
            if origin.get("create_page"):
                if origin["page_index"] != len(expected_pages):
                    raise RuntimeError("ID de page réservé incohérent")
                run(nx, "new-page", work, page)
                expected_pages.append(page)
            elif expected_pages[origin["page_index"]] != page:
                raise RuntimeError("ID de page différent de la phase 1")
        app = tomllib.loads((work / "app.toml").read_text(encoding="utf-8"))
        if app["pages"] != expected_pages or app["screen"] != model.split("_", 1)[0]:
            raise RuntimeError("Modèle ou registre de pages inattendu")
        definition = work / "pages" / (page + ".page.toml")
        data = tomllib.loads(definition.read_text(encoding="utf-8"))
        header = data["page"]
        if (header["name"], [header["w"], header["h"]]) != (page, size):
            raise RuntimeError("Identité ou dimensions de page inattendues")
        old_pic = header.get("pic")
        if old_pic and header.get("sta") == 2:
            old = native_background(work, page)
        else:
            old = None
        replace_name = None
        if old is None or old.read_bytes() != approved.read_bytes():
            replace_name = (old_pic if old is not None and
                            picture_used_only_on_page(work, old_pic, page) else None)
            name = import_picture(nx, work, approved, replace_name=replace_name)
            header.update(sta=2, pic=name)
            definition.write_text(page_file_text([header, *data.get("component", [])]),
                                  encoding="utf-8")
            if tomllib.loads(definition.read_text(encoding="utf-8")) != data:
                raise RuntimeError("Sérialisation native de page incohérente")
        if native_background(work, page).read_bytes() != approved.read_bytes():
            raise RuntimeError("Fond validé non importé à l'octet")
        if not new_hmi:
            old_app, new_app = read_app(initial), read_app(work)
            expected = dict(old_app, pages=expected_pages, pictures=new_app["pictures"])
            if new_app != expected or new_app["pictures"][:len(old_app["pictures"])] != old_app["pictures"]:
                raise RuntimeError("Registre ou réglages HMI modifiés hors périmètre")
            # Only the target definition, registry and its exclusive replaced
            # background may differ; other pages and resources stay intact.
            after = source_fingerprints(work)
            allowed = {"app.toml", f"pages/{page}.page.toml"}
            if replace_name:
                allowed.add(f"pictures/{replace_name}.png")
            for path, digest in inventory["source_files"].items():
                if path not in allowed and after.get(path) != digest:
                    raise RuntimeError(f"Modification hors périmètre : {path}")
            if _sha(official) != origin["hmi_sha256"]:
                raise RuntimeError("HMI maître modifié pendant la conception")
        run(nx, "check", work)
        # All checks succeeded; never replace an existing design.
        if _sha(dest / "request-plan.json") != plan_sha:
            raise RuntimeError("Demande modifiée pendant la conception")
        with (dest / "design-request.sha256").open("x", encoding="utf-8") as receipt:
            receipt.write(plan_sha + "\n")
        work.rename(output)
    print(f"[NEXTION HMI] Phase 3.1 : {output}")
    return output


def prepare_wallpaper(model, choice=None, png=None, approved_sha=None, hmi=None, *, show=False):
    """Phase 2: reuse prepared source; never modify a native image."""
    from validate_hmi import native_background, check_native_png, lock_background, read_wallpaper_lock
    if hmi and (Path(hmi).name != hmi or "/" in hmi or chr(92) in hmi):
        raise ValueError("Nom HMI invalide")
    new_dest = EDIT_ROOT / "new" / hmi if hmi else None
    dest = new_dest if new_dest and new_dest.is_dir() else EDIT_ROOT / model
    origin = json.loads((dest / "origin.json").read_text(encoding="utf-8"))
    size = origin["resolution"] if origin.get("create_hmi") else json.loads((dest / "inventory.json").read_text(encoding="utf-8"))["resolution"]
    page = origin["page"]
    saved = dest / "wallpaper.json"
    if choice is None and png is None and approved_sha is None and saved.is_file():
        target, lock = read_wallpaper_lock(saved)
        print(f"Fond déjà approuvé : {target}")
        return
    current = None if origin.get("create_page") else native_background(dest / "source", page)
    print("Fond natif : " + (str(current) if current else "aucun PNG natif"))
    if show and current is not None and choice is None and png is None:
        from PIL import Image
        with Image.open(current) as image:
            image.show(title="Fond natif actuel")
    if choice is None and png is not None:
        choice = "i"
    if choice is None:
        choice = input("Fond souhaité : conserver (c), importer/modifier/créer (i), annuler (a) : ").strip().lower()
    if choice == "a":
        return
    if choice == "c":
        if current is None:
            raise ValueError("Aucun fond PNG à conserver")
        png = current
    elif choice == "i":
        png = Path(png or input("Chemin du PNG définitif : ").strip())
    else:
        raise ValueError("Choix de fond invalide")
    # An already extracted native background can be smaller than its page.
    # Only retaining that exact verified resource (not importing a new one) is allowed.
    retained_size = None
    if choice == "c":
        from PIL import Image
        inventory = json.loads((dest / "inventory.json").read_text(encoding="utf-8"))
        if source_fingerprints(dest / "source") != inventory["source_files"]:
            raise ValueError("Extraction native modifiée")
        with Image.open(png) as image:
            retained_size = image.size
    digest = check_native_png(png, retained_size or size)
    print(f"PNG exact à présenter : {png} ; SHA-256 : {digest}")
    if choice == "c" and approved_sha is None:
        approved_sha = digest  # Explicitly retaining the existing native background.
    if approved_sha is None:
        if show:
            from PIL import Image
            with Image.open(png) as image:
                image.show(title="Fond définitif à valider")
        print("Validation utilisateur requise ; relancer avec --approved-sha après présentation du PNG.")
        return
    lock = lock_background(png, size, page, model, approved_sha, retained_native_size=retained_size)
    target = dest / "approved-wallpaper.png"
    if target.exists() and _sha(target) != digest:
        raise RuntimeError("Fond déjà verrouillé différent ; nouvelle préparation requise")
    if not target.exists():
        shutil.copyfile(png, target)
    if _sha(target) != digest:
        raise RuntimeError("Copie du PNG différente")
    lock["path"] = str(target)
    (dest / "wallpaper.json").write_text(json.dumps(lock, indent=2) + "\n", encoding="utf-8")


def is_empty_picture_slot(path):
    from PIL import Image
    with Image.open(path) as image:
        return image.size in ((1, 1), (2, 1))


def request_page_scope(workspace, origin):
    """Read the explicitly locked page scope; legacy plans remain single-page."""
    plan_path = Path(workspace) / "request-plan.json"
    if not plan_path.is_file():
        return [origin["page"]]
    plan = json.loads(plan_path.read_text(encoding="utf-8"))
    return validate_page_scope(workspace, origin, plan["pages"]) if "pages" in plan else [origin["page"]]


def validate_page_scope(workspace, origin, pages):
    """Secondary pages must exist; the primary page retains its graphic workflow."""
    if (not isinstance(pages, list) or not pages or
            any(not isinstance(p, str) for p in pages) or
            len(set(pages)) != len(pages) or origin["page"] not in pages):
        raise ValueError("Périmètre de pages invalide")
    import tomllib
    allowed = set(tomllib.loads((Path(workspace) / "source/app.toml").read_text(encoding="utf-8"))["pages"]) if not origin.get("create_hmi") else set()
    allowed.add(origin["page"])
    if not set(pages) <= allowed:
        raise ValueError("Page inconnue dans le périmètre")
    return pages


def encoding_migration(plan):
    """Only an explicitly locked Latin-9 to UTF-8 migration is supported."""
    migration = plan.get("encoding_migration")
    if migration is None:
        return False
    if migration != {"from": "iso-8859-15", "to": "utf-8"}:
        raise ValueError("Migration d’encodage non prise en charge")
    return True


def verify_font_encoding_migration(before, after):
    """Prove every glyph is identical by Unicode identity, metrics and pixels."""
    from nxwright.project.zi_font import decode_font
    old, new = (decode_font(p.read_bytes()) for p in (before, after))
    if old.encoding != "iso-8859-15" or new.encoding != "utf-8" or (
            old.name, old.height, old.rotation, old.smoothed) != (
            new.name, new.height, new.rotation, new.smoothed):
        raise ValueError(f"Police modifiée au-delà de l’encodage : {before.name}")
    def glyphs(font):
        return {(ord(bytes([code]).decode("iso8859_15")) if font.encoding == "iso-8859-15" else code):
                (glyph.advance, glyph.left, glyph.right, tuple(glyph.coverages()))
                for code, glyph in font.characters.items()}
    if glyphs(old) != glyphs(new):
        raise ValueError(f"Glyphes perdus ou modifiés : {before.name}")


def verify_secondary_page_layout(before, after, *, utf8_migration=False):
    """Functional secondary edits preserve every visual attribute and object ID."""
    import tomllib
    old, new = (tomllib.loads(p.read_text(encoding="utf-8")) for p in (before, after))
    if old["page"] != new["page"]:
        raise ValueError("Fond ou géométrie secondaire modifié")
    a, b = old.get("component", []), new.get("component", [])
    if len(b) < len(a):
        raise ValueError("Composant secondaire supprimé")
    for x, y in zip(a, b):
        # A UTF-8 byte sequence misread as Latin-9 must decode to precisely
        # the same Unicode text, never a new label or a different geometry.
        if utf8_migration and isinstance(x.get("txt"), str) and x.get("txt") != y.get("txt"):
            try:
                decoded = x["txt"].encode("iso8859_15").decode("utf-8")
            except (UnicodeEncodeError, UnicodeDecodeError) as error:
                raise ValueError("Texte secondaire non équivalent") from error
            if decoded != y.get("txt"):
                raise ValueError("Texte secondaire non équivalent")
            x = dict(x, txt=decoded)
        # A component rename and touch report mode are functional, not graphical.
        if {k:v for k,v in x.items() if k not in ("name", "sendkey")} != {
                k:v for k,v in y.items() if k not in ("name", "sendkey")}:
            raise ValueError("Aspect ou propriété secondaire modifié")
    if any(c.get("type") != "variable" for c in b[len(a):]):
        raise ValueError("Nouveau composant graphique secondaire interdit")


def locked_reference_pages(plan, scope):
    """Exact owner-authorized Git import; no wildcard or visual bypass."""
    reference = plan.get("reference_import")
    if reference is None:
        return {}
    import re
    if (not isinstance(reference, dict) or set(reference) != {"commit", "pages"}
            or not re.fullmatch(r"[0-9a-f]{40}", reference["commit"])):
        raise ValueError("Référence Git importée invalide")
    pages = reference["pages"]
    if (not isinstance(pages, dict) or not pages or not set(pages) <= set(scope)
            or "pageHomeAnim" in scope):
        raise ValueError("Pages graphiques hors périmètre")
    for page, hashes in pages.items():
        if (page == "pageHomeAnim" or not isinstance(hashes, dict)
                or set(hashes) != {".page.toml", ".nx"}
                or any(not re.fullmatch(r"[0-9a-f]{64}", sha) for sha in hashes.values())):
            raise ValueError("Import graphique non verrouillé ou Anim protégé")
    return pages


def verify_design_resources(workspace, origin, source):
    """Keep resource IDs, permitting in-place replacement of target-only PNGs."""
    import tomllib
    from hmi_build_cache import digest
    source = Path(source)
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    old = {}
    replaced = []
    scope = request_page_scope(workspace, origin)
    plan_path = workspace / "request-plan.json"
    plan = json.loads(plan_path.read_text(encoding="utf-8")) if plan_path.is_file() else {}
    migrate = encoding_migration(plan)
    reference_pages = locked_reference_pages(plan, scope)
    migrated_fonts = []
    if (len(scope) > 1 or migrate or reference_pages) and (workspace / "design-request.sha256").read_text(encoding="utf-8").strip() != _sha(workspace / "request-plan.json"):
        raise ValueError("Périmètre modifié après verrouillage")
    if not origin.get("create_hmi"):
        baseline = workspace / "source"
        receipt = json.loads((workspace / "inventory.json").read_text(encoding="utf-8"))
        if source_fingerprints(baseline) != receipt.get("source_files"):
            raise RuntimeError("Extraction de phase 1 modifiée ou non vérifiée")
        old = tomllib.loads((baseline / "app.toml").read_text(encoding="utf-8"))
        if migrate and (old.get("encoding"), app.get("encoding")) != ("iso-8859-15", "utf-8"):
            raise ValueError("Encodage de projet différent de la migration verrouillée")
        if not migrate and old.get("encoding") != app.get("encoding"):
            raise ValueError("Migration d’encodage non verrouillée")
        expected_pages = old["pages"] + ([origin["page"]] if origin.get("create_page") else [])
        if app["pages"] != expected_pages:
            raise ValueError("Registre de pages modifié hors périmètre")
        for key in ("pictures", "fonts", "animations", "videos", "sounds"):
            original = old.get(key, [])
            if app.get(key, [])[:len(original)] != original:
                raise ValueError(f"IDs de ressources existants modifiés : {key}")
        for path, expected in receipt["source_files"].items():
            if Path(path).parts[0] in ("pictures", "fonts", "animations", "videos", "sounds"):
                if not (source / path).is_file():
                    raise ValueError(f"Ressource existante supprimée : {path}")
                if digest(source / path) != expected:
                    asset = Path(path)
                    if migrate and asset.parts[0] == "fonts" and asset.suffix == ".zi":
                        verify_font_encoding_migration(baseline / path, source / path)
                        migrated_fonts.append(asset.stem)
                        continue
                    if (asset.parts[0] != "pictures" or asset.suffix != ".png"
                            or asset.stem not in old.get("pictures", [])):
                        raise ValueError(f"Ressource partagée ou hors périmètre modifiée : {path}")
                    previous_paths = picture_reference_paths(baseline, asset.stem)
                    paths = picture_reference_paths(source, asset.stem)
                    target_paths = {f"pages/{origin['page']}.page.toml", f"pages/{origin['page']}.nx"}
                    # The only exception for an already orphaned historical asset
                    # is an empty slot, preserving its ID and removing its data.
                    retired = not paths and is_empty_picture_slot(source / path)
                    exclusive = bool(previous_paths) and previous_paths <= target_paths
                    if not ((exclusive and (retired or bool(paths) and paths <= target_paths))
                            or (not previous_paths and retired)):
                        raise ValueError(f"Ressource partagée ou hors périmètre modifiée : {path}")
                    replaced.append(asset.stem)
            if Path(path).parts[0] == "pages" and path not in {
                    f"pages/{page}{suffix}" for page in scope for suffix in (".page.toml", ".nx")}:
                if not (source / path).is_file() or digest(source / path) != expected:
                    raise ValueError(f"Page hors périmètre modifiée : {path}")
    if migrate:
        from nxwright.project.zi_font import decode_font
        for name in app.get("fonts", []):
            if decode_font((source / "fonts" / (name + ".zi")).read_bytes()).encoding != "utf-8":
                raise ValueError(f"Police non migrée : {name}")
    for page, fingerprints in reference_pages.items():
        for suffix, expected in fingerprints.items():
            if _sha(source / "pages" / (page + suffix)) != expected:
                raise ValueError(f"Import graphique modifié après verrouillage : {page}{suffix}")
    for page in scope:
        if page != origin["page"] and page not in reference_pages:
            name = f"pages/{page}.page.toml"
            verify_secondary_page_layout(baseline / name, source / name, utf8_migration=migrate)
    originals = set(old.get("pictures", []))
    if originals and not origin.get("create_page"):
        page = origin["page"]
        names = [f"pages/{page}.page.toml", f"pages/{page}.nx"]
        def page_text(folder):
            return "\n".join((folder / path).read_text(encoding="utf-8")
                             for path in names if (folder / path).is_file())
        before, after = page_text(baseline), page_text(source)
        for name in sorted(originals):
            if name in before and name not in after and picture_used_only_on_page(baseline, name, page):
                if (not picture_reference_paths(source, name)
                        and not is_empty_picture_slot(source / "pictures" / (name + ".png"))):
                    raise ValueError(f"Ancienne image devenue inutile : {name}. "
                                     "Remplacer le fond/atlas dans son ID au lieu de l'ajouter ; "
                                     "si retrait nécessaire, vérifier les références dynamiques "
                                     "puis remplacer l'image par un emplacement neutre de 2×1 pixels.")
    seen = {}
    pictures = app.get("pictures", [])
    for name in pictures:
        path = source / "pictures" / (name + ".png")
        if not path.is_file():
            continue  # Other native image formats are checked by NXWright.
        checksum = digest(path)
        if checksum in seen and name not in originals:
            raise ValueError(f"PNG ajouté en double : {name} / {seen[checksum]}")
        seen.setdefault(checksum, name)
    return {"registered_pictures": len(pictures), "added_pictures": len(pictures)-len(originals),
            "replaced_pictures": sorted(replaced), "migrated_fonts": sorted(migrated_fonts),
            "new_duplicate_pngs": 0, "existing_ids_preserved": True}


def plan_review(model, *, hmi=None, source=None):
    """Prepare review inputs once, printing only reuse and outstanding work."""
    from validate_hmi import build_review_plan
    dest, origin = edit_workspace(model, hmi)
    if not origin.get("create_hmi") and origin["hmi_sha256"] != _sha(manufacturing_master(model)):
        raise RuntimeError("HMI maître modifié depuis la phase 1")
    source = source or dest / "design"
    path = ROOT / "nextion/component-contracts" / model / (origin["page"] + ".json")
    registry = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
    review, report = build_review_plan(ROOT, dest, source, registry)
    for filename, data in (("review-template.json", review), ("review-plan.json", report)):
        (dest / filename).write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    from hmi_process_support import dependency_candidates, write_json
    outstanding = sorted(set(report["contracts_required"]) | set(report["geometry_required"]))
    firmware_names = (outstanding if report['events_require_review'] or report['removed']
                      else report['contracts_required'])
    hints = dependency_candidates(ROOT, source, outstanding, firmware_names=firmware_names)
    write_json(dest / "dependency-candidates.json", hints)
    print(json.dumps(dict(contracts_required=report["contracts_required"],
                          geometry_required=report["geometry_required"],
                          reused=len(report["reuse_contracts"]),
                          events_require_review=report["events_require_review"],
                          dependency_hits=sum(map(len, hints.values())),
                          details=str(dest / "review-plan.json")), ensure_ascii=False))
    print(f"[NEXTION HMI] Revue à compléter : {dest / 'review-template.json'}")
    return report


def native_delta(before, after, path=()):
    """Return every changed native property, including additions and removals."""
    if type(before) is type(after) and isinstance(before, dict):
        result = set()
        for key in before.keys() | after.keys():
            if key not in before or key not in after:
                result.add(path + (key,))
            else:
                result.update(native_delta(before[key], after[key], path + (key,)))
        return result
    if type(before) is type(after) and isinstance(before, list) and len(before) == len(after):
        return set().union(*(native_delta(x, y, path + (i,)) for i, (x, y) in enumerate(zip(before, after))))
    return set() if type(before) is type(after) and before == after else {path}


def request_baseline(dest):
    dest = Path(dest)
    origin = dest / "origin.json"
    if origin.is_file() and json.loads(origin.read_text(encoding="utf-8")).get("create_hmi"):
        return {"@creation-plan": _sha(origin)}
    return source_fingerprints(dest / "source")


def lock_request_plan(dest, plan):
    """Record intent before the design tree exists; never overwrite a plan."""
    dest = Path(dest)
    if (dest / "design").exists():
        raise ValueError("Verrouiller la demande avant la conception")
    if not isinstance(plan.get("request"), str) or not plan["request"].strip():
        raise ValueError("Demande originale obligatoire")
    requirements = plan.get("requirements")
    if not isinstance(requirements, list) or not requirements or any(
            not isinstance(x, str) or not x.strip() for x in requirements) or len(set(requirements)) != len(requirements):
        raise ValueError("Exigences distinctes obligatoires")
    record = dict(request=plan["request"], requirements=requirements,
                  baseline=request_baseline(dest),
                  checks=plan.get("checks", []))
    if not isinstance(record["checks"], list):
        raise ValueError("Contrôles préalables invalides")
    if encoding_migration(plan):
        import tomllib
        if tomllib.loads((dest / "source/app.toml").read_text(encoding="utf-8")).get("encoding") != "iso-8859-15":
            raise ValueError("Encodage source incompatible avec la migration")
        record["encoding_migration"] = plan["encoding_migration"]
    if "pages" in plan:
        origin = json.loads((dest / "origin.json").read_text(encoding="utf-8"))
        record["pages"] = validate_page_scope(dest, origin, plan["pages"])
    if "reference_import" in plan:
        locked_reference_pages(plan, record.get("pages", []))
        subprocess.run(["git", "cat-file", "-e", plan["reference_import"]["commit"] + "^{commit}"],
                       cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        record["reference_import"] = plan["reference_import"]
    path = dest / "request-plan.json"
    with path.open("x", encoding="utf-8") as stream:
        json.dump(record, stream, ensure_ascii=False, sort_keys=True)
    return path


def verify_request_contract(dest, source, review):
    """Verify exact file changes against a separately recorded request contract."""
    contract_path = dest / "request-contract.json"
    contract = json.loads(contract_path.read_text(encoding="utf-8"))
    if not isinstance(contract.get("request"), str) or not contract["request"].strip():
        raise ValueError("Demande utilisateur obligatoire")
    requirements = contract.get("requirements")
    if not isinstance(requirements, list) or not requirements:
        raise ValueError("Contrat de modification vide")
    baseline = request_baseline(dest)
    actual = source_fingerprints(source)
    plan_path = dest / "request-plan.json"
    plan = json.loads(plan_path.read_text(encoding="utf-8"))
    receipt = dest / "design-request.sha256"
    if not receipt.is_file():
        raise ValueError("Empreinte de conception manquante")
    if receipt.read_text(encoding="utf-8").strip() != _sha(plan_path):
        raise ValueError("Demande modifiée après la conception")
    if (contract.get("plan_sha256") != _sha(plan_path)
            or plan["baseline"] != baseline or plan["request"] != contract["request"]
            or plan["requirements"] != [r.get("description") for r in requirements]):
        raise ValueError("Contrat différent de la demande verrouillée")
    planned_checks = plan.get("checks", [])
    actual_checks = [check for requirement in requirements for check in requirement.get("checks", [])]
    if planned_checks != actual_checks:
        raise ValueError("Valeurs attendues différentes du plan préalable")
    if contract.get("baseline") != baseline:
        raise ValueError("Référence du contrat modifiée")
    changed = {name for name in set(baseline) | set(actual) if name != "@creation-plan" and baseline.get(name) != actual.get(name)}
    allowed = set()
    subjective = []
    covered = {}
    import tomllib
    for requirement in requirements:
        checks = requirement.get("checks", [])
        if not isinstance(checks, list):
            raise ValueError("Contrôles invalides")
        if not checks:
            subjective.append(requirement.get("description"))
        for check in checks:
            name = check["file"]
            if name not in requirement.get("files", {}) or not name.endswith(".toml"):
                raise ValueError("Contrôle natif hors périmètre")
            value = tomllib.loads((Path(source) / name).read_text(encoding="utf-8"))
            for key in check["path"]:
                value = value[key]
            covered.setdefault(name, set()).add(tuple(check["path"]))
            if type(value) is not type(check["equals"]) or value != check["equals"]:
                raise ValueError(f"Propriété non conforme : {name} {check['path']}")
        if requirement.get("subjective") is True and checks:
            subjective.append(requirement.get("description"))
        if not isinstance(requirement.get("description"), str) or not requirement["description"].strip():
            raise ValueError("Exigence sans description")
        expected = requirement.get("files")
        if not isinstance(expected, dict) or not expected:
            raise ValueError("Exigence sans preuve vérifiable")
        for name, fingerprint in expected.items():
            if actual.get(name) != fingerprint or name not in changed:
                raise ValueError(f"Preuve non conforme : {name}")
            allowed.add(name)
    if changed != allowed:
        raise ValueError(f"Modifications hors contrat : {sorted(changed - allowed)}")
    for name in sorted(changed):
        old = dest / "source" / name
        new = Path(source) / name
        if name.endswith(".toml") and old.is_file() and new.is_file():
            delta = native_delta(tomllib.loads(old.read_text(encoding="utf-8")),
                                 tomllib.loads(new.read_text(encoding="utf-8")))
            missing = delta - covered.get(name, set())
            if missing:
                subjective.append("Propriétés non démontrées : " + name + " " + repr(sorted(missing, key=repr)))
        else:
            subjective.append("Ressource ou fichier non démontré : " + name)
    if subjective:
        declaration = review.get("request_conformity", {})
        if not all(issue in declaration.get("uncertainties", []) for issue in subjective):
            raise ValueError("Validation utilisateur requise pour : " + "; ".join(subjective))
    return _sha(contract_path)


def check_request_conformity(dest, source, review):
    """Require an explicit decision for declared uncertainty on exact sources."""
    import hashlib
    pending = dest / "request-uncertainty.json"
    declaration = review.get("request_conformity", {})
    if not isinstance(declaration, dict):
        raise ValueError("Déclaration de conformité invalide")
    issues = declaration.get("uncertainties", [])
    if not isinstance(issues, list) or any(not isinstance(x, str) or not x.strip() for x in issues):
        raise ValueError("Liste des incertitudes invalide")
    if not issues:
        if pending.exists():
            raise ValueError("Validation utilisateur en attente")
        return None
    evidence = dict(uncertainties=issues, source_files=source_fingerprints(source),
                    contract_sha256=_sha(dest / "request-contract.json") if (dest / "request-contract.json").is_file() else None)
    digest = hashlib.sha256(json.dumps(evidence, sort_keys=True, ensure_ascii=False).encode()).hexdigest()
    approval = declaration.get("owner_decision")
    if (not isinstance(approval, dict) or approval.get("approved") is not True
            or approval.get("evidence_sha256") != digest
            or not isinstance(approval.get("decision"), str) or not approval["decision"].strip()
            or not pending.is_file()
            or json.loads(pending.read_text(encoding="utf-8")).get("evidence_sha256") != digest):
        pending.write_text(json.dumps(dict(evidence, evidence_sha256=digest), indent=2,
                                      ensure_ascii=False), encoding="utf-8")
        raise ValueError(f"Validation utilisateur requise : {pending} ; SHA-256 {digest}")
    return dict(evidence_sha256=digest, owner_decision=approval)


def review_links(model, review_path, *, hmi=None, source=None, geometry=False, clean_unused=False):
    """Review phase 3 links without rebuilding, compiling or publishing."""
    from validate_hmi import validate_component_links, validate_design_geometry
    dest, origin = edit_workspace(model, hmi)
    if not origin.get("create_hmi") and origin["hmi_sha256"] != _sha(manufacturing_master(model)):
        raise RuntimeError("HMI maître modifié depuis la phase 1")
    source = source or dest / "design"
    review = json.loads(Path(review_path).read_text(encoding="utf-8"))
    contract_sha = verify_request_contract(dest, source, review) if geometry else None
    conformity = check_request_conformity(dest, source, review)
    registry_path = ROOT / "nextion/component-contracts" / model / (origin["page"] + ".json")
    local_registry = dest / "component-contracts.json"
    base_registry_sha = _sha(registry_path) if registry_path.is_file() else None
    previous_receipt_path = dest / "design-review.json"
    previous_receipt = (json.loads(previous_receipt_path.read_text(encoding="utf-8"))
                        if previous_receipt_path.is_file() else {})
    reuse_local = (local_registry.is_file()
                   and previous_receipt.get("contract_registry_sha256") == _sha(local_registry)
                   and previous_receipt.get("contract_registry_base_sha256") == base_registry_sha)
    registry_source = local_registry if reuse_local else registry_path
    registry = (json.loads(registry_source.read_text(encoding="utf-8")) if registry_source.is_file()
                else dict(schema=1, model=model, page=origin["page"], components={}))
    report = validate_component_links(ROOT, dest, source, review, registry=registry,
                                      clean_unused=clean_unused)
    updated_registry = report.pop("contract_registry", None)
    (dest / "link-review.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    # Full details stay in receipts; normal output is a short phase summary.
    print(f"[NEXTION HMI] {report['status']}: {len(report['reused_contracts'])} réutilisés, "
          f"{len(report['reviewed_components']) - len(report['reused_contracts'])} revus, "
          f"{len(report.get('unused_contracts', []))} inutilisés")
    if report["missing"]:
        print(json.dumps(report["missing"], indent=2, ensure_ascii=False))
        raise RuntimeError("Accès manquants : soumettre les propositions au propriétaire")
    if geometry:
        baseline_events = None
        if not origin.get("create_hmi") and not origin.get("create_page"):
            baseline = dest / "source"
            inventory = json.loads((dest / "inventory.json").read_text(encoding="utf-8"))
            if inventory.get("source_files") == source_fingerprints(baseline):
                baseline_events = baseline / "pages" / (origin["page"] + ".nx")
        report["geometry"] = validate_design_geometry(source, review, report,
            registry=updated_registry, clean_unused=clean_unused, baseline_events=baseline_events)
        print(f"[NEXTION HMI] Géométrie : {len(report['geometry']['reused_geometry'])} réutilisées, "
              f"{report['geometry']['components']} contrôlées")
        report["resources"] = verify_design_resources(dest, origin, source)
        report["pages"] = request_page_scope(dest, origin)
        nx = shutil.which("nxwright") or legacy.nxwright_path()
        run(nx, "check", source)
        report["source_files"] = source_fingerprints(source)
        if updated_registry is None:
            raise RuntimeError("Registre de contrats non validé")
        local_registry.write_text(json.dumps(updated_registry, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        report["contract_registry_sha256"] = _sha(local_registry)
        report["contract_registry_base_sha256"] = base_registry_sha
        report["request_contract_sha256"] = contract_sha
        report["request_conformity"] = conformity
        report["status"] = "DESIGN_SOURCE_REVIEW_COMPLETE"
        (dest / "design-review.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n",
                                                 encoding="utf-8")
        (dest / "request-uncertainty.json").unlink(missing_ok=True)
        print("[NEXTION HMI] Phase 3 source review complete; phase 4 required")
    return report


def fabrication_cache_key(nx, receipt_path, source, model):
    """Cache only reproducible native bitmap/font projects and cached firmware.

    If the tool environment cannot be completely fingerprinted, compile rather
    than guessing. Approval is never part of this cache.
    """
    import tomllib
    from hmi_build_cache import inventory
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    if app.get("sounds") or app.get("videos") or any(p.suffix == ".svg" for p in source.rglob("*")):
        return None
    try:
        command = [str(python_in_venv()), "-c",
            "import json,sysconfig; from nxwright.project.picture_cache import cache_folder; "
            "p=cache_folder(); print(json.dumps([sysconfig.get_paths()['purelib'],str(p/'firmware') if p else None]))"]
        site, firmware = json.loads(subprocess.check_output(command, cwd=ROOT, text=True))
        if not firmware or not Path(firmware).is_dir() or not any(Path(firmware).rglob("*.bin")):
            return None
        def files(root):
            root = Path(root)
            return inventory(root, sorted(p for p in root.rglob("*")
                if p.is_file() and "__pycache__" not in p.parts and p.suffix != ".pyc"))
        script_dir = ROOT / "nextion/scripts"
        inputs = dict(model=model, version=VERSION, review=_sha(receipt_path),
            source=source_fingerprints(source), nxwright=_sha(nx),
            python=_sha(python_in_venv()), packages=files(site),
            firmware=files(firmware), scripts=files(script_dir),
            platform=sys.platform)
        return hashlib.sha256(json.dumps(inputs, sort_keys=True).encode()).hexdigest()
    except (OSError, ValueError, subprocess.CalledProcessError):
        return None


def cached_fabrication(dest, key, receipt_path):
    if key is None:
        return None
    for stage in sorted(dest.glob("phase4-*"), reverse=True):
        try:
            cached = json.loads((stage / "cache-key.json").read_text(encoding="utf-8"))
            receipt_file = stage / "fabrication.json"
            receipt = json.loads(receipt_file.read_text(encoding="utf-8"))
            if (cached != {"key": key, "receipt_sha256": _sha(receipt_file)}
                    or receipt["design_review_sha256"] != _sha(receipt_path)
                    or receipt["extracted_files"] != source_fingerprints(stage / "extracted")
                    or _sha(stage / "approved-wallpaper.png") != receipt["wallpaper_sha256"]
                    or _sha(stage / "design-review.json") != receipt["design_review_sha256"]):
                continue
            if receipt.get("contract_registry_sha256") and _sha(stage / "component-contracts.json") != receipt["contract_registry_sha256"]:
                continue
            if all((stage / name).stat().st_size == data["size"] and
                   _sha(stage / name) == data["sha256"] for name, data in receipt["artifacts"].items()):
                return stage
        except (OSError, KeyError, ValueError):
            continue
    return None


def fabricate(model, *, hmi=None, source=None):
    """Phase 4: consume the phase 3 receipt; stage only, never publish."""
    dest, origin = edit_workspace(model, hmi)
    source = Path(source or dest / "design").resolve()
    if (dest / "request-uncertainty.json").exists():
        raise ValueError("Validation utilisateur en attente : fabrication bloquée")
    receipt_path = dest / "design-review.json"
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    if receipt.get("request_contract_sha256") != _sha(dest / "request-contract.json"):
        raise ValueError("Contrat de modification absent ou modifié")
    if (receipt["status"] != "DESIGN_SOURCE_REVIEW_COMPLETE"
            or receipt["model"] != model or receipt["page"] != origin["page"]
            or receipt["source_files"] != source_fingerprints(source)):
        raise RuntimeError("Sources modifiées : reprendre la phase 3 concernée")
    if not origin.get("create_hmi") and origin["hmi_sha256"] != _sha(manufacturing_master(model)):
        raise RuntimeError("HMI maître modifié depuis la phase 1")
    if receipt["wallpaper_sha256"] != _sha(dest / "approved-wallpaper.png"):
        raise RuntimeError("Fond verrouillé modifié")
    nx = Path(shutil.which("nxwright") or legacy.nxwright_path()).resolve()
    registry = dest / "component-contracts.json"
    if receipt.get("contract_registry_sha256") and (
            not registry.is_file() or _sha(registry) != receipt["contract_registry_sha256"]):
        raise RuntimeError("Contrats modifiés depuis la phase 3")
    cache_key = fabrication_cache_key(nx, receipt_path, source, model)
    cached = cached_fabrication(dest, cache_key, receipt_path)
    if cached is not None:
        print(f"[NEXTION HMI] Cache de fabrication vérifié, revue visuelle obligatoire : {cached}")
        return cached
    stage = Path(tempfile.mkdtemp(prefix="phase4-", dir=dest))
    shutil.copy2(dest / "approved-wallpaper.png", stage / "approved-wallpaper.png")
    for name in ("wallpaper.json", "design-review.json", "link-review.json"):
        shutil.copy2(dest / name, stage / name)
    if receipt.get("contract_registry_sha256"):
        shutil.copy2(registry, stage / "component-contracts.json")
    from functools import partial
    invoke = partial(run, log_file=stage / "fabrication.log")
    candidate = stage / origin["hmi"]
    recovered = stage / "extracted"
    invoke(nx, "build", source, candidate)
    _extract(nx, candidate, recovered, runner=invoke)
    invoke(python_in_venv(), NEXTION_PREVIEW, "compare", source, recovered)
    scope = receipt.get("pages", [origin["page"]])
    for page in scope:
        invoke(python_in_venv(), NEXTION_PREVIEW, "preview", recovered,
            stage / "previews", "--model", model, "--page", page)
    if model == SMALL:
        _compile_small(nx, recovered, stage / _asset_name(model, "tft", origin.get("version", VERSION)), runner=invoke)
    else:
        from nextion_tft_selection import release_sources
        firmware_sources = {target: path for target, path in release_sources(ROOT, VERSION).items()
                            if target in (BIG, ALL_TFT[2])}
        # Reuse firmware from already validated TFTs. NXWright verifies its
        # pinned version and hashes independently; no network download.
        large.build(argparse.Namespace(migrate_6=False, source=recovered,
                    legacy_hmi=None, version=origin.get("version", VERSION), ignore_editor_sync=True,
                    nxwright=nx, download=False), destination=stage, build_hmi=False,
                    runner=invoke, firmware_sources=firmware_sources)
    artifacts = [candidate, *sorted(stage.glob("*.tft")), *sorted((stage / "previews").glob("*.png"))]
    report = {"status": "GRAPHIC_APPROVAL_REQUIRED", "model": model,
              "page": origin["page"], "pages": scope, "hmi": origin["hmi"], "version": origin.get("version", VERSION), "base_master_sha256": origin.get("hmi_sha256"), "wallpaper_sha256": receipt["wallpaper_sha256"],
              "design_review_sha256": _sha(receipt_path),
              "extracted_files": source_fingerprints(recovered),
              "artifacts": {p.relative_to(stage).as_posix(): {"sha256": _sha(p),
                            "size": p.stat().st_size} for p in artifacts}}
    if receipt.get("contract_registry_sha256"):
        report["contract_registry_sha256"] = receipt["contract_registry_sha256"]
        report["contract_registry_base_sha256"] = receipt.get("contract_registry_base_sha256")
    (stage / "fabrication.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    final_key = fabrication_cache_key(nx, receipt_path, source, model)
    if final_key is not None and (cache_key is None or cache_key == final_key):
        (stage / "cache-key.json").write_text(json.dumps(
            {"key": final_key, "receipt_sha256": _sha(stage / "fabrication.json")}) + "\n", encoding="utf-8")
    print(f"[NEXTION HMI] HMI de travail non publié, validation graphique requise : {stage}")
    return stage


def runtime_evidence(stage):
    """Verify every native capture and its binding to fabrication and scenario."""
    stage = Path(stage).resolve()
    fabrication = stage / "fabrication.json"
    receipt = json.loads(fabrication.read_text(encoding="utf-8"))
    master = stage / receipt.get("hmi", _asset_name(receipt["model"], "HMI"))
    if (_sha(master) != receipt["artifacts"][master.name]["sha256"]
            or receipt["extracted_files"] != source_fingerprints(stage / "extracted")):
        raise ValueError("Fabrication modifiée")
    directory = stage / "runtime-validation"
    report_path = directory / "runtime-report.json"
    report = json.loads(report_path.read_text(encoding="utf-8"))
    scenario = directory / "scenario.json"
    if (report["status"] != "RUNTIME_SCENARIOS_PASSED"
            or report["fabrication_sha256"] != _sha(fabrication)
            or report["hmi_sha256"] != _sha(master)
            or (report["model"], report["page"]) != (receipt["model"], receipt["page"])
            or report["scenario_sha256"] != _sha(scenario)
            or not report["captures"]):
        raise ValueError("Preuves dynamiques invalides")
    scenario_data = json.loads(scenario.read_text(encoding="utf-8"))
    cases = scenario_data["cases"]
    secondary = set(receipt.get("pages", [receipt["page"]])) - {receipt["page"]}
    if not secondary <= {case.get("start_page") for case in cases}:
        raise ValueError("Preuves dynamiques secondaires incomplètes")
    if ((scenario_data["model"], scenario_data["page"]) != (receipt["model"], receipt["page"])
            or len(cases) != len(report["captures"])
            or set(report["captures"]) != {case["name"] for case in cases}):
        raise ValueError("Captures dynamiques incomplètes")
    files = {report_path.relative_to(stage).as_posix(): _sha(report_path),
             scenario.relative_to(stage).as_posix(): _sha(scenario)}
    for name, digest in report["captures"].items():
        path = directory / (name + ".png")
        if path.parent != directory or _sha(path) != digest:
            raise ValueError(f"Capture modifiée : {name}")
        files[path.relative_to(stage).as_posix()] = digest
    return files


def runtime_stage(stage, scenario):
    """Resume only an intact run in the same fully fingerprinted environment."""
    from hmi_build_cache import cache_hit, record_success
    stage = Path(stage).resolve()
    directory = stage / "runtime-validation"
    previous_files = None
    if directory.exists():
        try:
            previous_files = runtime_evidence(stage)
        except (OSError, ValueError, KeyError):
            pass
    if scenario is None and previous_files is not None:
        scenario = directory / "scenario.json"
    if scenario is None:
        from validate_hmi import generate_runtime_scenario
        registry_path = stage / "component-contracts.json"
        receipt = json.loads((stage / "fabrication.json").read_text())
        if _sha(registry_path) != receipt.get("contract_registry_sha256"):
            raise ValueError("Registre de contrats non vérifié")
        registry = json.loads(registry_path.read_text())
        import tomllib
        definition = stage / "extracted/pages" / (receipt["page"] + ".page.toml")
        components = {c["name"] for c in tomllib.loads(definition.read_text()).get("component", [])}
        scenario = stage / "generated-runtime-scenario.json"
        scenario.write_text(json.dumps(generate_runtime_scenario(registry, receipt["model"],
                             receipt["page"], components), indent=2) + "\n")
    scenario = Path(scenario).resolve()
    receipt_path = stage / "fabrication.json"
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    if receipt["extracted_files"] != source_fingerprints(stage / "extracted"):
        raise RuntimeError("Extraction de fabrication modifiée")
    master = stage / receipt.get("hmi", _asset_name(receipt["model"], "HMI"))
    if _sha(master) != receipt["artifacts"][master.name]["sha256"]:
        raise RuntimeError("HMI de fabrication modifié")
    nx = Path(shutil.which("nxwright") or legacy.nxwright_path()).resolve()
    environment = fabrication_cache_key(nx, receipt_path, stage / "extracted", receipt["model"])
    scenario_data = json.loads(scenario.read_text(encoding="utf-8"))
    secondary = set(receipt.get("pages", [receipt["page"]])) - {receipt["page"]}
    tested = {case.get("start_page") for case in scenario_data["cases"]}
    if not secondary <= tested:
        raise ValueError(f"Scénarios secondaires manquants : {sorted(secondary - tested)}")
    scenario_sha = _sha(scenario)
    key = hashlib.sha256((environment + scenario_sha).encode()).hexdigest() if environment else None
    previous_cases = {}
    if previous_files is not None:
        previous_cases = {c["name"]: c for c in json.loads(
            (directory / "scenario.json").read_text())["cases"]}
    current_cases = {c["name"]: c for c in json.loads(scenario.read_text())["cases"]}
    scenario_delta = dict(added=sorted(current_cases.keys() - previous_cases.keys()),
                          removed=sorted(previous_cases.keys() - current_cases.keys()),
                          modified=sorted(n for n in current_cases.keys() & previous_cases.keys()
                                          if current_cases[n] != previous_cases[n]))
    if key and previous_files is not None:
        try:
            if cache_hit(stage, stage / "runtime-cache.json", key, list(previous_files)):
                (stage / "runtime-resume.json").write_text(json.dumps(
                    dict(cache_hit=True, scenario_delta=scenario_delta), indent=2) + "\n")
                print(f"[NEXTION HMI] Simulation vérifiée réutilisée : {directory}")
                return directory
        except (OSError, ValueError, KeyError):
            pass
    # Keep old evidence intact until a new execution actually succeeds.
    with tempfile.TemporaryDirectory(prefix="runtime-", dir=stage) as tmp:
        working = Path(tmp) / "captures"
        snapshot = Path(tmp) / "scenario.json"
        shutil.copy2(scenario, snapshot)
        if _sha(snapshot) != scenario_sha:
            raise RuntimeError("Scénario modifié avant les essais")
        run(python_in_venv(), NEXTION_PREVIEW, "runtime", stage / "extracted", working,
            "--model", receipt["model"], "--page", receipt["page"], "--scenario", snapshot)
        shutil.copy2(snapshot, working / "scenario.json")
        result_path = working / "runtime-report.json"
        result = json.loads(result_path.read_text(encoding="utf-8"))
        if result["scenario_sha256"] != scenario_sha:
            raise RuntimeError("Scénario modifié pendant les essais")
        result["hmi_sha256"] = _sha(master)
        result["fabrication_sha256"] = _sha(receipt_path)
        result_path.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        if directory.exists():
            archive = Path(tempfile.mkdtemp(prefix="runtime-previous-", dir=stage))
            directory.rename(archive / directory.name)
        working.rename(directory)
    files = runtime_evidence(stage)
    if key and environment == fabrication_cache_key(nx, receipt_path, stage / "extracted", receipt["model"]):
        record_success(stage, stage / "runtime-cache.json", key, list(files))
    (stage / "runtime-resume.json").write_text(json.dumps(
        dict(cache_hit=False, scenario_delta=scenario_delta), indent=2) + "\n")
    print(f"[NEXTION HMI] Captures dynamiques : {directory}")
    return directory


def automatic_approval(stage, visual_review, *, write=True):
    """Bind an actual visual review to every exact artifact; never infer it from a green test."""
    stage = Path(stage)
    receipt_path = stage / "fabrication.json"
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    master = receipt.get("hmi", _asset_name(receipt["model"], "HMI"))
    evidence = runtime_evidence(stage)
    visual = json.loads(Path(visual_review).read_text(encoding="utf-8"))
    expected = {"fabrication_sha256": _sha(receipt_path),
                "runtime_files": evidence,
                "wallpaper_sha256": receipt["wallpaper_sha256"],
                "previews": {name: record["sha256"] for name, record in receipt["artifacts"].items()
                             if name.startswith("previews/")}}
    if (any(visual.get(k) != v for k, v in expected.items())
            or not expected["previews"]
            or visual.get("visual_comparison_passed") is not True
            or visual.get("runtime_review_passed") is not True
            or not isinstance(visual.get("reviewer"), str) or not visual["reviewer"].strip()
            or not isinstance(visual.get("notes"), str) or not visual["notes"].strip()):
        raise ValueError("Revue réelle des PNG et états dynamiques requise pour le HMI exact")
    wallpaper = stage / "approved-wallpaper.png"
    lock = json.loads((stage / "wallpaper.json").read_text())
    if (lock.get("status") != "owner-approved" or lock.get("sha256") != receipt["wallpaper_sha256"]
            or (lock.get("model"), lock.get("page")) != (receipt["model"], receipt["page"])
            or _sha(wallpaper) != receipt["wallpaper_sha256"]):
        raise ValueError("Fond approuvé modifié")
    for name, record in receipt["artifacts"].items():
        if _sha(stage / name) != record["sha256"]:
            raise ValueError(f"Artefact modifié : {name}")
    design_review = json.loads((stage / "design-review.json").read_text(encoding="utf-8"))
    owner_approval = "Autorisation permanente, procédure 4.3"
    if design_review.get("request_conformity"):
        import hashlib
        digest = hashlib.sha256(json.dumps(expected, sort_keys=True, ensure_ascii=False).encode()).hexdigest()
        decision = visual.get("owner_decision")
        if (not isinstance(decision, dict) or decision.get("approved") is not True
                or decision.get("evidence_sha256") != digest
                or not isinstance(decision.get("decision"), str) or not decision["decision"].strip()):
            raise ValueError(f"Accord utilisateur explicite sur les rendus exacts requis : {digest}")
        owner_approval = decision
    approval = dict(approved_hmi_sha256=receipt["artifacts"][master]["sha256"],
                    wallpaper_sha256=receipt["wallpaper_sha256"],
                    owner_approval=owner_approval,
                    visual_comparison_passed=True, runtime_review_passed=True,
                    runtime_files=evidence, visual_review=visual)
    if not write:
        return approval
    path = stage / "approval.json"
    path.write_text(json.dumps(approval, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return path


def complete_update(model, scenario, destination, *, hmi=None, source=None, stage=None,
                       visual_review=None, base=None):
    """Chain existing phases 4–6, pausing at real visual evidence or verified transport."""
    from nextion_git_publish import prepare_update, verify_update_package
    start = time.monotonic()
    timings = {}
    if stage is None:
        stage = fabricate(model, hmi=hmi, source=source)
    else:
        stage = Path(stage).resolve()
        # Resume only the exact phase-3 inputs and current master.
        dest, origin = edit_workspace(model, hmi)
        if (dest / "request-uncertainty.json").exists():
            raise ValueError("Validation utilisateur en attente : reprise bloquée")
        receipt = json.loads((stage / "fabrication.json").read_text())
        if (receipt["model"] != model or receipt["page"] != origin["page"]
                or receipt["design_review_sha256"] != _sha(dest / "design-review.json")
                or json.loads((dest / "design-review.json").read_text())["source_files"]
                != source_fingerprints(source or dest / "design")
                or (not origin.get("create_hmi") and origin["hmi_sha256"] != _sha(manufacturing_master(model)))):
            raise ValueError("Reprise impossible : sources ou maître modifiés")
    timings["fabrication_s"] = round(time.monotonic() - start, 3)
    tick = time.monotonic()
    runtime_stage(stage, scenario)
    timings["runtime_s"] = round(time.monotonic() - tick, 3)
    receipt = json.loads((stage / "fabrication.json").read_text())
    report = dict(status="VISUAL_REVIEW_REQUIRED", stage=str(stage), model=model,
                  page=receipt["page"], version=receipt.get("version", VERSION), wallpaper_sha256=receipt["wallpaper_sha256"],
                  artifacts=receipt["artifacts"], durations=timings,
                  firmware=firmware_impact(base),
                  physical_ota_tested=False, published_commit=None,
                  runtime_resume=json.loads((stage / "runtime-resume.json").read_text()))
    report["artifacts"] = {name: {**artifact, "size_mib": round(artifact["size"] / 1048576, 3)}
                           for name, artifact in receipt["artifacts"].items()}
    from hmi_process_support import visual_inputs, review_template
    report["visual_review_inputs"] = visual_inputs(stage)
    report_path = stage / "process-report.json"
    if report_path.is_file():
        previous = json.loads(report_path.read_text())
        if previous.get("published_commit"):
            raise ValueError("Colis déjà publié ; conserver le rapport de publication")
    report_path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
    if visual_review is None:
        template = review_template(stage)
        print(f"[NEXTION HMI] Modèle de revue : {template} ; SHA-256 : {_sha(template)}")
        print(f"[NEXTION HMI] Examiner les PNG natifs et les états : {report_path}")
        return report
    tick = time.monotonic()
    approval = automatic_approval(stage, visual_review)
    verify_tft(stage, receipt["artifacts"][receipt.get("hmi", _asset_name(model, "HMI"))]["sha256"])
    timings["approval_and_tft_s"] = round(time.monotonic() - tick, 3)
    tick = time.monotonic()
    destination = Path(destination).resolve()
    plan_path = destination.parent / (destination.name + ".publication-plan.json")
    if destination.exists():
        plan = verify_update_package(ROOT, stage, destination, approval)
    else:
        plan = prepare_update(ROOT, stage, destination, approval)
        plan_path.write_text(json.dumps(plan, indent=2) + "\n")
    timings["package_s"] = round(time.monotonic() - tick, 3)
    report.update(status=plan["status"], publication_plan=str(plan_path),
                  transfer=plan["transfer"])
    report_path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
    print(f"[NEXTION HMI] Colis vérifié ; transfert Git authentifié restant : {plan_path}")
    return report


def firmware_impact(base):
    """Conservative source diff; unknown base never means NO."""
    def git(*args):
        return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
    if not base:
        return dict(base=None, flowio="À VÉRIFIER", spiffs="À VÉRIFIER",
                    remotedisplay="À VÉRIFIER", commands=[],
                    reason="Base des firmwares installés non fournie")
    try:
        reference = git("rev-parse", "--verify", base + "^{commit}")
        changed = set(git("diff", "--name-only", reference, "--").splitlines())
        changed.update(git("ls-files", "--others", "--exclude-standard").splitlines())
    except subprocess.CalledProcessError:
        return dict(base=base, flowio="À VÉRIFIER", spiffs="À VÉRIFIER",
                    remotedisplay="À VÉRIFIER", commands=[], reason="Base firmware compatible non disponible")
    # All non-Nextion source/configuration paths remain conservative.
    # Root build scripts and shared code may affect both builds.
    known = {"README.md", "AGENTS.md", "LICENSE", "MIGRATION.md"}
    paths = [p for p in sorted(changed) if p not in known
             and not p.startswith(("nextion/", "docs/"))]
    flow = [p for p in paths if not p.startswith("NextionRemoteDisplay/")]
    remote = paths  # RemoteDisplay also embeds assets from the root data tree.
    # RemoteDisplay deliberately reuses Flow.io and shared build inputs.
    return dict(base=reference, flowio="OUI" if flow else "NON",
                spiffs="OUI" if flow else "NON",
                remotedisplay="OUI" if remote else "NON",
                spiffs_reason="Le build Flow.io produit le couple firmware + SPIFFS pour OTA",
                flowio_paths=flow, remotedisplay_paths=remote,
                commands=(["pio run -e Flowio-waveshare-esp32-s3"] if flow else []) +
                         (["pio run -e NextionRemoteDisplay"] if remote else []),
                condition="Firmware installé issu de cette base compatible")


def verify_tft(stage, approved_sha):
    """Phase 5: verify the exact approved HMI; no build or publication."""
    from nextion_tft_selection import MAX_TFT_BYTES
    stage = Path(stage).resolve()
    receipt_path = stage / "fabrication.json"
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    model = receipt["model"]
    if receipt["status"] != "GRAPHIC_APPROVAL_REQUIRED" or model not in MODEL_SET:
        raise ValueError("Reçu de fabrication invalide")
    master = receipt.get("hmi", _asset_name(model, "HMI"))
    models = (SMALL,) if model == SMALL else ALL_TFT[1:]
    expected = {master, *(_asset_name(m, "tft", receipt.get("version", VERSION)) for m in models),
                *(f"previews/{model}-{page}.png" for page in receipt.get("pages", [receipt["page"]]))}
    if set(receipt["artifacts"]) != expected:
        raise ValueError("Inventaire de fabrication incomplet")
    if not approved_sha or approved_sha != receipt["artifacts"][master]["sha256"]:
        raise ValueError("Approbation graphique du HMI exact requise")
    for name, record in receipt["artifacts"].items():
        path = stage / name
        if not path.is_file() or path.stat().st_size != record["size"] or _sha(path) != record["sha256"]:
            raise RuntimeError(f"Artefact de phase 4 modifié : {name}")
    tfts = {}
    for target in models:
        name = _asset_name(target, "tft", receipt.get("version", VERSION))
        record = receipt["artifacts"][name]
        if not 4096 <= record["size"] <= MAX_TFT_BYTES:
            raise ValueError(f"Limite OTA dépassée : {name}")
        tfts[target] = {"file": name, **record}
    report = {"status": "OTA_ARTIFACTS_VERIFIED", "model": model,
              "approved_hmi_sha256": approved_sha, "fabrication_sha256": _sha(receipt_path),
              "tfts": tfts, "runtime_ota_tested": False}
    (stage / "ota-review.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"[NEXTION HMI] {report['status']} : {len(tfts)} TFT ; {stage / 'ota-review.json'}")
    return report


def apply(model: str, *, publish: bool = True) -> None:
    if model not in MODEL_SET:
        raise ValueError(f"Invalid HMI model: {model}")
    dest = EDIT_ROOT / model
    if (dest / "design").exists():
        raise RuntimeError("Conception phase 3 présente : passer par la validation phase 4, pas apply historique")
    origin_file = dest / "origin.json"
    try:
        origin = json.loads(origin_file.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise RuntimeError(f"No prepared HMI edit workspace for {model}") from error
    official = tracking.hmi_path(ROOT, model)
    if (origin.get("format") != 1 or origin.get("model") != model or
            origin.get("hmi_sha256") != _sha(official)):
        raise RuntimeError("Official HMI was modified after prepare; "
                           "worktree kept intact, no overwrite")
    if origin.get("create_page"):
        from audit_anim_extraction import page_names
        if origin["page"] not in page_names(dest / "source"):
            raise RuntimeError("Nouvelle page non fabriquée en phase 3")
    compile_from_hmi(editable_model=model, editable_source=dest / "source", publish=publish)
    shutil.rmtree(dest)
    print(f"[NEXTION HMI] {model}: updated official HMI is now the sole reference")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("lock-request", "compile", "force", "prepare", "apply", "wallpaper", "design", "plan-review", "links", "finish-design", "fabricate", "runtime", "verify-tft", "prepare-update", "complete", "confirm-publication", "firmware-impact", "publish-release", "status", "resume", "review-template", "record-review", "visual-delta", "catalog", "publish-update", "verify-package", "import-picture"))
    parser.add_argument("--model", choices=MODEL_SET)
    parser.add_argument("--hmi", help="Nom exact du HMI maître")
    parser.add_argument("--page", help="Nom exact de la page à modifier")
    parser.add_argument("--no-publish", action="store_true",
                        help="Validate and update local artifacts without committing or pushing")
    parser.add_argument("--background-choice", choices=("c", "i", "a"))
    parser.add_argument("--png", type=Path)
    parser.add_argument("--approved-sha")
    parser.add_argument("--show", action="store_true", help="Afficher les PNG dans la visionneuse locale")
    parser.add_argument("--clean-unused-contracts", action="store_true",
                        help="Explicit owner request only: remove contracts of absent components")
    parser.add_argument("--review", type=Path, help="Phase 3.3 reviewed component contracts (JSON)")
    parser.add_argument("--design-source", type=Path, help="Phase 3 working source, default phase 3 design tree")
    parser.add_argument("--stage", type=Path, help="Phase 4 fabrication folder")
    parser.add_argument("--release-stages", type=Path, nargs=2, help="Two verified phase 5 fabrication folders")
    parser.add_argument("--scenario", type=Path)
    parser.add_argument("--approval", type=Path)
    parser.add_argument("--destination", type=Path)
    parser.add_argument("--base", help="Commit compatible des firmwares installés, pas la tête de publication Git")
    parser.add_argument("--branch")
    parser.add_argument("--commit")
    parser.add_argument("--baseline-stage", type=Path)
    parser.add_argument("--reviewer")
    parser.add_argument("--notes")
    parser.add_argument("--template-sha")
    parser.add_argument("--visual-passed", action="store_true")
    parser.add_argument("--runtime-passed", action="store_true")
    parser.add_argument("--detail", action="store_true")
    parser.add_argument("--verbose", action="store_true", help="Afficher les sorties détaillées des outils")
    args = parser.parse_args()
    if args.verbose:
        os.environ["NEXTION_VERBOSE"] = "1"
    from hmi_process_support import (summary, stage_status, review_template, compose_review,
                                     visual_delta, component_catalog, write_json)
    if args.action == "lock-request":
        if not args.model or not args.review:
            parser.error("lock-request requires --model --review (JSON request plan)")
        workspace, _ = edit_workspace(args.model, args.hmi)
        print(lock_request_plan(workspace, json.loads(args.review.read_text(encoding="utf-8"))))
        return
    if args.action == "catalog":
        if not args.model:
            parser.error("catalog requires --model")
        workspace, origin = edit_workspace(args.model, args.hmi)
        source = workspace / "source"
        if origin.get("create_hmi") or _sha(manufacturing_master(args.model)) != origin["hmi_sha256"] or source_fingerprints(source) != json.loads((workspace / "inventory.json").read_text())["source_files"]:
            raise ValueError("Extraction de référence non vérifiée")
        catalog = component_catalog(source)
        path = workspace / "component-catalog.json"
        write_json(path, catalog)
        print(json.dumps(dict(catalog=str(path), pages=len(catalog["pages"]),
                              pictures=len(catalog["pictures"]), duplicates=len(catalog["duplicates"]))))
        return
    if args.action == "import-picture":
        if not args.model or not args.png:
            parser.error("import-picture requires --model --png")
        workspace, _ = edit_workspace(args.model, args.hmi)
        # Reuse the existing deterministic importer: no duplicate slot, no deletion.
        source = workspace / "design"
        if not source.is_dir():
            raise ValueError("Conception absente")
        print(import_picture(legacy.nxwright_path(), source, args.png))
        return
    if args.action in ("status", "resume", "review-template", "record-review", "visual-delta", "publish-update", "verify-package"):
        if args.action == "resume":
            if not args.model or not args.destination:
                parser.error("resume requires --model --destination")
            if args.stage:
                state = stage_status(args.stage)
                if state.get("published_commit") or (state["status"] == "UPDATE_PACKAGE_READY_NOT_PUBLISHED" and not args.approval):
                    print(json.dumps(state, ensure_ascii=False))
                    return
            if args.stage:
                workspace, origin = edit_workspace(args.model, args.hmi)
                source = Path(args.design_source or workspace / "design").resolve()
                receipt = workspace / "design-review.json"
                nx = Path(shutil.which("nxwright") or legacy.nxwright_path()).resolve()
                key = fabrication_cache_key(nx, receipt, source, args.model)
                candidate = args.stage.resolve()
                if (key is None or cached_fabrication(candidate.parent, key, receipt) != candidate):
                    raise ValueError("Cache de fabrication non vérifié ; relancer resume sans --stage pour reconstruire")
            # Without explicit stage, fabricate automatically selects the verified
            # cache entry or builds afresh; the simulation cache is checked too.
            complete_update(args.model, args.scenario, args.destination, hmi=args.hmi,
                               source=args.design_source, stage=args.stage,
                               visual_review=args.approval, base=args.base)
            return
        if args.action == "status" and not args.stage:
            if not args.model:
                print(json.dumps(dict(status="HMI_SELECTION_REQUIRED", models=MODEL_SET)))
                return
            workspace = EDIT_ROOT / args.model
            if not (workspace / "origin.json").is_file() and not args.hmi:
                print(json.dumps(dict(status="PREPARE_REQUIRED", model=args.model)))
                return
            workspace, origin = edit_workspace(args.model, args.hmi)
            if not origin.get("create_hmi") and _sha(manufacturing_master(args.model)) != origin["hmi_sha256"]:
                raise ValueError("Maître modifié : reprendre prepare")
            if not origin.get("create_hmi") and source_fingerprints(workspace / "source") != json.loads((workspace / "inventory.json").read_text())["source_files"]:
                raise ValueError("Extraction modifiée : reprendre prepare")
            action = "wallpaper"
            if (workspace / "wallpaper.json").is_file():
                from validate_hmi import read_wallpaper_lock
                read_wallpaper_lock(workspace / "wallpaper.json")
                action = "design"
                if (workspace / "design").is_dir():
                    action = "plan-review"
                    receipt = workspace / "design-review.json"
                    if receipt.is_file():
                        data = json.loads(receipt.read_text())
                        if (data["status"] == "DESIGN_SOURCE_REVIEW_COMPLETE" and
                            data["source_files"] == source_fingerprints(workspace / "design")):
                            action = "resume"
            print(json.dumps(dict(status="WORKSPACE_VERIFIED", model=args.model,
                                  page=origin["page"], next_action=action, workspace=str(workspace)),
                             ensure_ascii=False))
            return
        if not args.stage:
            parser.error("action requires --stage")
        stage = args.stage.resolve()
        if args.action == "status":
            result = stage_status(stage)
            if args.detail and (stage / "process-report.json").is_file():
                result = json.loads((stage / "process-report.json").read_text())
        elif args.action == "review-template":
            path = review_template(stage)
            result = dict(template=str(path), sha256=_sha(path))
        elif args.action == "record-review":
            if not all((args.review, args.reviewer, args.notes, args.template_sha)):
                parser.error("record-review requires --review --reviewer --notes --template-sha and both pass flags")
            compose_review(stage, args.review, args.reviewer, args.notes, args.template_sha,
                           visual_passed=args.visual_passed, runtime_passed=args.runtime_passed)
            result = dict(review=str(args.review), status="OBSERVATIONS_RECORDED")
        elif args.action == "visual-delta":
            if not args.baseline_stage:
                parser.error("visual-delta requires --baseline-stage")
            result = visual_delta(stage, args.baseline_stage)
        else:
            if not args.destination or not args.branch:
                parser.error("publish-update requires --destination --branch")
            report_path = stage / "process-report.json"
            report = json.loads(report_path.read_text())
            destination = args.destination.resolve()
            plan_path = destination.parent / (destination.name + ".publication-plan.json")
            if report.get("publication_plan") != str(plan_path) or stage_status(stage)["status"] != "UPDATE_PACKAGE_READY_NOT_PUBLISHED":
                raise ValueError("Rapport non lié au colis prêt")
            if args.action == "verify-package":
                from nextion_git_publish import verified_publication_plan, expected_update_tree, _git, _is_ci, _github_origin
                if _is_ci() or args.branch != _git(ROOT, "symbolic-ref", "--quiet", "--short", "HEAD"):
                    raise ValueError("Branche de travail requise, hors CI")
                urls = _git(ROOT, "remote", "get-url", "--push", "--all", "origin").splitlines()
                if len(urls) != 1 or not _github_origin(urls[0]):
                    raise ValueError("Remote GitHub non autorisé")
                plan = verified_publication_plan(ROOT, stage, destination)
                print(json.dumps(dict(base=plan["base_commit"], tree=_git(ROOT, "rev-parse",
                           plan["base_commit"] + "^{tree}"), plan=str(plan_path), sha256=_sha(plan_path),
                           expected_tree=expected_update_tree(ROOT, destination, plan))))
                return
            from nextion_git_publish import publish_update
            confirmation = publish_update(ROOT, stage, destination, args.branch)
            report.update(status=confirmation["status"], published_commit=confirmation["commit"], branch=args.branch)
            write_json(report_path, report)
            result = summary(report)
        print(json.dumps(result, ensure_ascii=False))
        return
    if args.action == "confirm-publication":
        if not all((args.stage, args.destination, args.branch, args.commit)):
            parser.error("confirm-publication requires --stage --destination --branch --commit")
        from nextion_git_publish import confirm_update_publication
        report_path = args.stage / "process-report.json"
        report = json.loads(report_path.read_text())
        plan_path = args.destination.resolve().parent / (args.destination.name + ".publication-plan.json")
        if (report.get("publication_plan") != str(plan_path)
                or report["visual_review_inputs"]["fabrication_sha256"] != _sha(args.stage / "fabrication.json")):
            raise ValueError("Rapport non lié au colis")
        confirmation = confirm_update_publication(ROOT, args.destination.resolve(), args.branch, args.commit)
        report.update(status=confirmation["status"], published_commit=confirmation["commit"],
                      branch=confirmation["branch"])
        report_path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
        print(json.dumps(report if args.detail else summary(report), ensure_ascii=False))
        return
    if args.branch or args.commit:
        parser.error("--branch and --commit require confirm-publication")
    if args.action == "complete":
        if not args.model or not args.destination:
            parser.error("complete requires --model --destination; optional --scenario --stage --approval --base")
        complete_update(args.model, args.scenario, args.destination, hmi=args.hmi,
                           source=args.design_source, stage=args.stage, visual_review=args.approval,
                           base=args.base)
        return
    if args.action == "firmware-impact":
        if not args.base:
            parser.error("firmware-impact requires --base (compatible Git reference)")
        print(json.dumps(firmware_impact(args.base), ensure_ascii=False))
        return
    if args.action == "runtime":
        if not args.stage:
            parser.error("runtime requires --stage; optional --scenario or reviewed contract cases")
        runtime_stage(args.stage, args.scenario)
        return
    if args.action == "prepare-update":
        if not args.stage or not args.approval or not args.destination:
            parser.error("prepare-update requires --stage --approval --destination")
        from nextion_git_publish import prepare_update
        report = prepare_update(ROOT, args.stage, args.destination, args.approval)
        plan = args.destination.parent / (args.destination.name + ".publication-plan.json")
        plan.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(f"[NEXTION] Plan de transfert : {plan}")
        return
    if any((args.scenario, args.approval, args.destination, args.base)):
        parser.error("Options réservées aux contrôles runtime, fabrication et firmware")
    if args.clean_unused_contracts and args.action != "finish-design":
        parser.error("--clean-unused-contracts requires finish-design")
    if args.action == "publish-release":
        if not args.release_stages or any((args.stage, args.model, args.hmi, args.page, args.review, args.design_source, args.png, args.background_choice, args.approved_sha, args.show)):
            parser.error("publish-release requires --release-stages (two verified fabrications)")
        from nextion_git_publish import publish_release
        publish_release(ROOT, args.release_stages, dry_run=args.no_publish)
        return
    if args.release_stages:
        parser.error("--release-stages requires publish-release")
    if args.action == "verify-tft":
        if not args.stage or not args.approved_sha or any((args.model, args.hmi, args.page, args.review, args.design_source, args.png, args.background_choice, args.show)):
            parser.error("verify-tft requires --stage and --approved-sha; never publishes")
        verify_tft(args.stage, args.approved_sha)
        return
    if args.stage:
        parser.error("--stage is only supported with verify-tft")
    if args.action == "fabricate":
        if not args.model or args.review or args.page or args.png or args.approved_sha or args.background_choice or args.show:
            parser.error("fabricate requires --model; optional --hmi/--design-source; never publishes")
        fabricate(args.model, hmi=args.hmi, source=args.design_source)
        return
    if args.action == "design":
        if not args.model or args.review or args.design_source or args.page or args.no_publish or args.png or args.approved_sha or args.background_choice or args.show:
            parser.error("design requires --model and optionally --hmi; it never publishes")
        prepare_design(args.model, hmi=args.hmi)
        return
    if args.action == "plan-review":
        if not args.model or args.review or args.page or args.png or args.approved_sha or args.background_choice or args.show:
            parser.error("plan-review requires --model; optional --hmi/--design-source")
        plan_review(args.model, hmi=args.hmi, source=args.design_source)
        return
    if args.action in ("links", "finish-design"):
        if not args.model or not args.review:
            parser.error("--model and --review required for links")
        review_links(args.model, args.review, hmi=args.hmi, source=args.design_source,
                     geometry=args.action == "finish-design", clean_unused=args.clean_unused_contracts)
        return
    if args.review or args.design_source:
        parser.error("Link review options require links action")
    if args.action == "wallpaper":
        if not args.model:
            parser.error("--model required for wallpaper")
        prepare_wallpaper(args.model, args.background_choice, args.png, args.approved_sha, args.hmi, show=args.show)
        return
    if args.background_choice or args.png or args.approved_sha or args.show:
        parser.error("Wallpaper options require wallpaper action")
    if args.action in ("prepare", "apply"):
        if args.action == "apply" and not args.model:
            parser.error("--model is required for apply")
        if args.action == "apply" and (args.hmi or args.page):
            parser.error("--hmi and --page are only supported with prepare")
        if args.action == "prepare":
            if args.no_publish:
                parser.error("prepare never publishes; --no-publish is unnecessary")
            prepare(args.model, hmi=args.hmi, page=args.page)
        else:
            apply(args.model, publish=not args.no_publish)
    elif args.model or args.hmi or args.page:
        parser.error("--model is only supported with prepare/apply")
    else:
        compile_from_hmi(force=args.action == "force", publish=not args.no_publish)


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print(f"\n[NEXTION ÉCHEC] {error}", file=sys.stderr, flush=True)
        if os.environ.get("NEXTION_DEBUG") == "1":
            raise
        sys.exit(1)

