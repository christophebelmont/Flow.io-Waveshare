"""Economical, evidence-preserving helpers for the six-phase HMI process."""
from pathlib import Path
import json
import re
import tomllib

from hmi_build_cache import digest, inventory


def write_json(path, data):
    """Atomically replace generated metadata, never the HMI or its artwork."""
    import os
    import tempfile
    path = Path(path)
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent,
                                     delete=False) as stream:
        tmp = Path(stream.name)
        try:
            json.dump(data, stream, indent=2, ensure_ascii=False)
            stream.write("\n")
        except BaseException:
            stream.close()
            tmp.unlink()
            raise
    try:
        os.replace(tmp, path)
    finally:
        tmp.unlink(missing_ok=True)


def summary(report):
    """Keep detailed hashes and transfer maps on disk, not in tool output."""
    transfer = report.get("transfer", {})
    return dict(status=report["status"], model=report.get("model"), page=report.get("page"),
                stage=report.get("stage"), published_commit=report.get("published_commit"),
                captures=sum(name.endswith(".png") for name in
                             report.get("visual_review_inputs", {}).get("runtime_files", {})),
                upload_blobs=len(transfer.get("upload_blobs", {})),
                upload_bytes=transfer.get("upload_bytes", 0),
                firmware={key: report.get("firmware", {}).get(key) for key in
                          ("base", "flowio", "spiffs", "remotedisplay", "commands", "condition", "reason", "spiffs_reason")},
                physical_ota_tested=report.get("physical_ota_tested", False))


def visual_inputs(stage):
    from hmi_reference import runtime_evidence
    receipt_path = stage / "fabrication.json"
    receipt = json.loads(receipt_path.read_text())
    return dict(fabrication_sha256=digest(receipt_path),
                wallpaper_sha256=receipt["wallpaper_sha256"], runtime_files=runtime_evidence(stage),
                previews={name: record["sha256"] for name, record in receipt["artifacts"].items()
                          if name.startswith("previews/")})


def review_template(stage):
    """Repair/regenerate only derived review metadata, never positive answers."""
    stage = Path(stage)
    target = stage / "visual-review-template.json"
    write_json(target, dict(**visual_inputs(stage), reviewer="", notes="",
                            visual_comparison_passed=False, runtime_review_passed=False))
    return target


def compose_review(stage, output, reviewer, notes, evidence_sha, *, visual_passed, runtime_passed):
    """Bind actual observations to the exact template the reviewer inspected."""
    stage = Path(stage)
    template = stage / "visual-review-template.json"
    if digest(template) != evidence_sha:
        raise ValueError("Modèle de revue modifié depuis son examen")
    inputs = visual_inputs(stage)
    saved = json.loads(template.read_text())
    if any(saved.get(key) != value for key, value in inputs.items()):
        raise ValueError("Preuves modifiées depuis la revue")
    if not visual_passed or not runtime_passed or not reviewer.strip() or not notes.strip():
        raise ValueError("Observations et deux validations réelles obligatoires")
    output = Path(output)
    if output.suffix != ".json" or output.resolve() == template.resolve():
        raise ValueError("Destination de revue JSON distincte requise")
    result = dict(**inputs, reviewer=reviewer, notes=notes,
                  visual_comparison_passed=True, runtime_review_passed=True)
    if output.exists() and json.loads(output.read_text()) != result:
        raise ValueError("Destination existante différente ; préserver la preuve précédente")
    write_json(output, result)


def pixel_delta(before, after, output=None):
    """Exact RGB differences, with native-resolution crops. No visual approval."""
    from PIL import Image, ImageChops
    with Image.open(before) as a, Image.open(after) as b:
        if a.size != b.size:
            raise ValueError("Résolutions différentes")
        a, b = a.convert("RGB"), b.convert("RGB")
        delta = ImageChops.difference(a, b)
        channels = delta.split()
        mask = ImageChops.lighter(ImageChops.lighter(channels[0], channels[1]), channels[2])
        box = mask.getbbox()
        changed = sum(mask.histogram()[1:])
        if box and output:
            output = Path(output)
            output.mkdir(parents=True, exist_ok=True)
            a.crop(box).save(output / "before.png")
            b.crop(box).save(output / "after.png")
            delta.crop(box).save(output / "delta.png")
        return dict(bbox=box, changed_pixels=changed, total_pixels=a.width * a.height)


def visual_delta(stage, baseline):
    """Compare equivalent scenario cases, preserving all full native captures."""
    stage, baseline = Path(stage), Path(baseline)
    current, previous = visual_inputs(stage), visual_inputs(baseline)
    def cases(folder):
        data = json.loads((folder / "runtime-validation/scenario.json").read_text())
        return data, {c["name"]: c for c in data["cases"]}
    now, a = cases(stage)
    old, b = cases(baseline)
    if (now["model"], now["page"]) != (old["model"], old["page"]):
        raise ValueError("Comparaison entre pages/modèles différents")
    output = stage / "visual-delta"
    output.mkdir(exist_ok=True)
    report = {}
    # A changed preceding case may affect subsequent state; comparison is
    # informational, and never substitutes for reviewing the current captures.
    for name, case in a.items():
        filename = f"runtime-validation/{name}.png"
        if name not in b or case != b[name]:
            report[name] = {"status": "REVIEW_REQUIRED_DIFFERENT_CASE"}
        elif filename in current["runtime_files"] and filename in previous["runtime_files"]:
            report[name] = pixel_delta(baseline / filename, stage / filename, output / "runtime" / name)
    for filename in current["previews"].keys() & previous["previews"].keys():
        if digest(stage / filename) != current["previews"][filename] or digest(baseline / filename) != previous["previews"][filename]:
            raise ValueError("Aperçu modifié")
        report[filename] = pixel_delta(baseline / filename, stage / filename, output / "preview" / Path(filename).relative_to("previews"))
    write_json(output / "report.json", dict(current=current["fabrication_sha256"],
               baseline=previous["fabrication_sha256"], cases=report,
               removed_cases=sorted(b.keys()-a.keys()), visual_approval=False))
    return dict(report=str(output / "report.json"), compared=sum("bbox" in v for v in report.values()),
                changed=sum(bool(v.get("bbox")) for v in report.values()),
                review_required=sum("status" in v for v in report.values()))


def dependency_candidates(root, source, names, *, firmware_names=None):
    """Literal reference index, not an exhaustive semantic dependency proof."""
    root, source = Path(root), Path(source)
    names = sorted(set(names))
    if not names:
        return {}
    pattern = re.compile(r"(?<![A-Za-z0-9_])(?:" + "|".join(map(re.escape, names)) + r")(?![A-Za-z0-9_])")
    firmware_names = set(names if firmware_names is None else firmware_names)
    result = {name: [] for name in names}
    trees = [(root, root / folder) for folder in
             ("src", "include", "shared", "lib", "NextionRemoteDisplay/src",
              "NextionRemoteDisplay/include", "NextionRemoteDisplay/lib")]
    trees.append((source, source))
    for base, folder in trees:
        if base != source and not firmware_names:
            continue
        for path in sorted(folder.rglob("*")):
            if not path.is_file() or path.suffix not in (".c", ".cpp", ".h", ".hpp", ".nx", ".toml", ".ino"):
                continue
            for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                for name in set(pattern.findall(line)):
                    if base != source and name not in firmware_names:
                        continue
                    result[name].append(dict(scope="native" if base == source else "firmware",
                                             path=path.relative_to(base).as_posix(), line=number))
    return result


def component_catalog(source):
    """Index reusable components from the verified native extraction, not copies."""
    source = Path(source)
    app = tomllib.loads((source / "app.toml").read_text())
    images = {}
    for name in app.get("pictures", []):
        path = source / "pictures" / (name + ".png")
        if path.is_file():
            images[name] = dict(path=str(path), sha256=digest(path))
    pages = {}
    for name in app["pages"]:
        data = tomllib.loads((source / "pages" / (name + ".page.toml")).read_text())
        pages[name] = [dict(component=c, pictures=sorted({v for v in c.values()
                       if isinstance(v, str) and v in images})) for c in data.get("component", [])]
    by_digest = {}
    for name, item in images.items():
        by_digest.setdefault(item["sha256"], []).append(name)
    return dict(pages=pages, pictures=images,
                duplicates=[group for group in by_digest.values() if len(group)>1],
                note="Réemploi via import_picture ; ne jamais supprimer/décaler les IDs existants.")


def stage_status(stage):
    """Verify local evidence before reporting progress; not a remote attestation."""
    stage = Path(stage).resolve()
    receipt = json.loads((stage / "fabrication.json").read_text())
    for name, record in receipt["artifacts"].items():
        if digest(stage / name) != record["sha256"]:
            raise ValueError(f"Artefact modifié : {name}")
    if receipt["extracted_files"] != inventory(stage / "extracted", sorted(p for p in
            (stage / "extracted").rglob("*") if p.is_file())):
        raise ValueError("Extraction modifiée")
    report_path = stage / "process-report.json"
    if not report_path.is_file():
        return dict(status="FABRICATION_VERIFIED", next_action="complete", stage=str(stage))
    report = json.loads(report_path.read_text())
    if report["visual_review_inputs"] != visual_inputs(stage):
        raise ValueError("Preuves du rapport périmées")
    result = summary(report)
    result["next_action"] = {
        "VISUAL_REVIEW_REQUIRED": "review-template / record-review puis resume",
        "UPDATE_PACKAGE_READY_NOT_PUBLISHED": "publish-update",
        "UPDATE_PUBLICATION_CONFIRMED": "aucune (confirmation distante historique)"
    }.get(report["status"], "vérifier les reçus")
    return result
