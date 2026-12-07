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


def lock_background(path, size, page, model, approved_sha, *, retained_native_size=None):
    native_size = tuple(retained_native_size or size)
    if any(n <= 0 or n > limit for n, limit in zip(native_size, size)) or len(native_size) != 2:
        raise ValueError("Fond natif hors de la page")
    digest = check_native_png(path, native_size)
    if digest != approved_sha:
        raise ValueError("SHA-256 du PNG approuvé différent")
    return dict(status="owner-approved", page=page, model=model,
                width=size[0], height=size[1], path=str(path), sha256=digest,
                **({"retained_native_size": list(native_size)} if native_size != tuple(size) else {}))


def read_wallpaper_lock(lock_path):
    """Consume the phase-two approval without asking the owner again."""
    lock_path = Path(lock_path)
    lock = json.loads(lock_path.read_text(encoding="utf-8"))
    if lock["status"] != "owner-approved":
        raise ValueError("Fond non approuvé")
    path = lock_path.parent / "approved-wallpaper.png"
    size = (lock["width"], lock["height"])
    native_size = lock.get("retained_native_size", size)
    if len(native_size) != 2 or any(n <= 0 or n > limit for n, limit in zip(native_size, size)):
        raise ValueError("Fond natif hors de la page")
    if check_native_png(path, native_size) != lock["sha256"]:
        raise ValueError("Fond approuvé modifié")
    return path, lock


# Each direction has three separate evidence chains. A protocol enum alone
# does not establish availability of the value or its command handler.
LINK_TARGETS = {
    "flowio": "src/",
    "uart": "src/Modules/HMIModule/Drivers/",
    "remotedisplay": "NextionRemoteDisplay/src/",
}


def _digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _required_text(record, key):
    value = record.get(key)
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"Missing review detail: {key}")
    return value


def _check_link_evidence(root, target, evidence):
    """Bind a source review to its exact source files and line ranges."""
    if not isinstance(evidence, list) or not evidence:
        raise ValueError(f"Missing source evidence for {target}")
    has_target = False
    for item in evidence:
        relative = Path(item["path"])
        path = (root / relative).resolve()
        if relative.is_absolute() or not path.is_relative_to(root):
            raise ValueError("Evidence outside repository")
        if not path.is_file() or _digest(path) != item["sha256"]:
            raise ValueError(f"Stale or missing source evidence: {relative}")
        first, last = item["lines"]
        if not (type(first) is int and type(last) is int and
                1 <= first <= last <= len(path.read_text(encoding="utf-8").splitlines())):
            raise ValueError(f"Invalid source line range: {relative}")
        has_target |= relative.as_posix().startswith(LINK_TARGETS[target])
    if not has_target:
        raise ValueError(f"No implementation evidence for {target}")


# Conservative dependency boundary: geometry-only changes can reuse a
# contract; changes to native event code or firmware sources require review.
def event_digest(path):
    """Ignore only blank lines; preserve every nonempty line and its indentation.

    Nextion event files have line-based instructions, not multiline strings.
    Do not strip comments, tokens, or whitespace inside instructions.
    """
    return hashlib.sha256("\n".join(line for line in path.read_text(encoding="utf-8").splitlines()
                                      if line.strip()).encode()).hexdigest()


def contract_context(root, source, dependencies=None, *, legacy=False, event_override=None):
    root, source = Path(root), Path(source)
    files = []
    if dependencies is None:
        for folder in ("src", "include", "shared", "lib",
                       "NextionRemoteDisplay/src", "NextionRemoteDisplay/include",
                       "NextionRemoteDisplay/lib"):
            files.extend(p for p in (root / folder).rglob("*") if p.is_file())
        files.extend(p for p in (root / "platformio.ini", root / "NextionRemoteDisplay/platformio.ini") if p.is_file())
    else:
        for name in dependencies:
            rel = Path(name)
            path = (root / rel).resolve()
            if rel.is_absolute() or not path.is_relative_to(root.resolve()) or not path.is_file():
                raise ValueError(f"Contract dependency missing or outside repository: {name}")
            files.append(path)
    native = sorted(p for p in (source / "pages").glob("*.nx") if p.is_file())
    if (source / "program.nx").is_file():
        native.append(source / "program.nx")
    import tomllib
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    data = {
        "firmware": {p.relative_to(root).as_posix(): _digest(p) for p in sorted(set(files))},
        "native_events": {p.relative_to(source).as_posix(): (_digest(p) if legacy else event_digest(p)) for p in native},
        "page_order": app["pages"],
        "globals": {p.name: _digest(p) for p in (source / "pages").glob("globals.page.toml")},
    }
    if event_override is not None:
        path, digest = event_override
        if path not in data["native_events"]:
            raise ValueError("Unknown native event scope")
        data["native_events"][path] = digest
    return hashlib.sha256(json.dumps(data, sort_keys=True).encode()).hexdigest()


def contract_signature(component, context, *, legacy=False):
    omitted = {"x", "y", "w", "h"}
    # A native text's presentation is checked by geometry/runtime, not by
    # the UART/UDP access review. Keep text, length, type and all other fields.
    if not legacy and component.get("type") == "text":
        omitted.update(("font", "pco", "bco", "xcen", "ycen"))
    semantic = {k: v for k, v in component.items() if k not in omitted}
    return hashlib.sha256(json.dumps([context, semantic], sort_keys=True).encode()).hexdigest()


def contract_entry_context(root, source, entry, broad_context, *, legacy=False, event_override=None):
    dependencies = entry.get("dependencies")
    if dependencies is None:
        return broad_context
    _required_text(entry, "dependency_review")
    if not isinstance(dependencies, list) or not dependencies or any(not isinstance(p, str) for p in dependencies):
        raise ValueError("Explicit contract dependencies must be a nonempty file list")
    evidence = {item["path"] for direction in entry["directions"].values()
                for target in direction["targets"].values() for item in target["evidence"]}
    if not evidence <= set(dependencies):
        raise ValueError("Explicit dependencies must include all transport evidence")
    return contract_context(root, source, dependencies, legacy=legacy, event_override=event_override)


def reusable_contract(root, source, component, record, context, baseline=None, reviewed_unaffected_page=None):
    """Migrate only records proven against the exact verified baseline.

    Unverified historical entries remain stale. A change to firmware or any
    nonblank native instruction still invalidates implicit dependencies.
    """
    entry = record["contract"]
    candidate = contract_signature(component, contract_entry_context(root, source, entry, context))
    if record.get("signature") == candidate:
        return True
    if baseline is None:
        return False
    old_source, old_component, old_context, new_context = baseline
    old_legacy = contract_entry_context(root, old_source, entry, old_context, legacy=True)
    old_normal = contract_entry_context(root, old_source, entry, new_context)
    if record.get("signature") not in (contract_signature(old_component, old_legacy, legacy=True),
                                       contract_signature(old_component, old_normal)):
        return False
    if candidate == contract_signature(old_component, old_normal):
        return True
    if reviewed_unaffected_page is None:
        return False
    # The designer explicitly reviewed the complete event delta and excluded
    # this component. Substitute only the old target-page event digest, not
    # globals, other pages, firmware, program, or component semantics.
    rel = f"pages/{reviewed_unaffected_page}.nx"
    override = (rel, event_digest(old_source / rel))
    adjusted = contract_context(root, source, event_override=override)
    adjusted = contract_entry_context(root, source, entry, adjusted, event_override=override)
    return contract_signature(component, adjusted) == contract_signature(old_component, old_normal)


def review_delta(workspace, source, page, current, events):
    """Single source for review coverage and the machine-generated plan."""
    origin = json.loads((workspace / "origin.json").read_text(encoding="utf-8"))
    previous, previous_events = {}, None
    if not origin.get("create_hmi") and not origin.get("create_page"):
        inventory = json.loads((workspace / "inventory.json").read_text(encoding="utf-8"))
        old = next(p for p in inventory["pages"] if p["name"] == page)
        previous = {c["name"]: c for c in old["components"]}
        previous_events = old["events_sha256"]
        # The extraction is protected by the phase 1 receipt. Only compare
        # semantic events when the original file is available and hash-valid.
        old_events = workspace / "source" / "pages" / (page + ".nx")
        if old_events.is_file() and _digest(old_events) == previous_events:
            if event_digest(old_events) == event_digest(events):
                previous_events = _digest(events)
    changed = {name for name, value in current.items() if previous.get(name) != value}
    return changed, previous, previous_events != _digest(events)


def stale_contracts(root, source, current, registry, context, baseline, unaffected_page=None,
                    event_components=()):
    """Existing contracts can become stale even when their component is unchanged."""
    stale = set()
    for name, record in registry.get("components", {}).items():
        if name not in current:
            continue
        try:
            valid = reusable_contract(root, source, current[name], record, context, baseline.get(name),
                                      unaffected_page if name not in event_components else None)
        except (OSError, ValueError, KeyError):
            valid = False
        if not valid:
            stale.add(name)
    return stale


def generate_runtime_scenario(registry, model, page, components=None):
    """Expand explicit reviewed cases; never infer commands or expected values from prose."""
    if (registry["model"], registry["page"]) != (model, page):
        raise ValueError("Runtime contracts belong to another page")
    cases = []
    names = set()
    for component, record in registry["components"].items():
        if components is not None and component not in components:
            continue
        for case in record["contract"].get("runtime_cases", []):
            name = case["name"]
            if name in names or not case.get("steps") or not any(
                    case.get(key) for key in ("values", "serial", "pixels", "gauge_samples")):
                raise ValueError(f"Invalid or duplicate explicit runtime case: {component}/{name}")
            names.add(name)
            cases.append(case)
    if not cases:
        raise ValueError("No explicit reviewed runtime cases; use a declared scenario")
    return dict(model=model, page=page, cases=cases)


def build_review_plan(root, workspace, source, registry):
    """Generate hashes and a minimal skeleton, never fabricate a contract."""
    import tomllib
    root, workspace, source = map(Path, (root, workspace, source))
    origin = json.loads((workspace / "origin.json").read_text(encoding="utf-8"))
    page = origin["page"]
    definition = source / "pages" / (page + ".page.toml")
    events = source / "pages" / (page + ".nx")
    current = {c["name"]: c for c in tomllib.loads(definition.read_text(encoding="utf-8")).get("component", [])}
    changed, previous, events_changed = review_delta(workspace, source, page, current, events)
    _, lock = read_wallpaper_lock(workspace / "wallpaper.json")
    review = dict(page=page, model=origin["model"], page_sha256=_digest(definition),
                  events_sha256=_digest(events), components={},
                  geometry=dict(wallpaper_sha256=lock["sha256"], components={}))
    if events_changed:
        # Explicit semantic review still required; no guessing event ownership.
        review.update(event_review="", event_components=[])
    saved = registry.get("components", {})
    catalog = {}
    for record in saved.values():
        for direction in record["contract"]["directions"].values():
            for target in direction["targets"].values():
                for evidence in target["evidence"]:
                    key = hashlib.sha256(json.dumps(evidence, sort_keys=True).encode()).hexdigest()
                    catalog[key] = evidence
    if catalog:
        review["evidence_catalog"] = catalog
    context = contract_context(root, source)
    baseline = verified_contract_baseline(root, workspace, previous)
    baseline_events = (workspace / "source/pages" / (page + ".nx")) if baseline else None
    stale = stale_contracts(root, source, current, registry, context, baseline)
    changed.update(stale)
    reusable = []
    for name in sorted(changed):
        record = saved.get(name)
        if record:
            try:
                if reusable_contract(root, source, current[name], record, context, baseline.get(name)):
                    reusable.append(name)
            except (ValueError, OSError, KeyError):
                pass
    geometry_required = set(changed)
    reusable_geometry = []
    for name, record in registry.get("geometry", {}).items():
        if name not in current:
            continue
        try:
            valid = geometry_record_matches(source, current, name, record, lock["sha256"], events, baseline_events)
        except (ValueError, OSError, KeyError):
            valid = False
        if valid:
            reusable_geometry.append(name)
        else:
            geometry_required.add(name)
    from hmi_geometry import required_gauge_samples, expected_gauge_samples
    gauges = {name: required_gauge_samples(record["spec"]["anchors"], record["spec"]["thresholds"])
              for name, record in registry.get("geometry", {}).items()
              if name in geometry_required and name not in reusable_geometry
              and record["spec"]["kind"] == "gauge"}
    from hmi_build_cache import inventory
    before = (json.loads((workspace / "inventory.json").read_text()).get("source_files", {})
              if (workspace / "inventory.json").is_file() else {})
    after = inventory(source, sorted(p for p in source.rglob("*") if p.is_file()))
    resource_delta = {name: "added" if name not in before else "removed" if name not in after else "modified"
                      for name in sorted(before.keys() | after.keys())
                      if before.get(name) != after.get(name) and
                      Path(name).parts[0] in ("pictures", "fonts", "sounds", "videos")}
    return review, dict(stale_dependencies=sorted(stale), resource_delta=resource_delta,
                        changed=sorted(changed), removed=sorted(set(previous)-current.keys()),
                        events_require_review=events_changed, reuse_contracts=reusable,
                        contracts_required=sorted(changed-set(reusable)),
                        geometry_required=sorted(geometry_required-set(reusable_geometry)),
                        reusable_geometry=sorted(set(reusable_geometry)&geometry_required),
                        unchanged_geometry_count=len(set(reusable_geometry)-geometry_required),
                        gauge_sample_inputs=gauges,
                        gauge_expected_tips={name: expected_gauge_samples(registry["geometry"][name]["spec"])
                                             for name in gauges})


def verified_contract_baseline(root, workspace, previous):
    baseline = workspace / "source"
    inventory_path = workspace / "inventory.json"
    if not previous or not inventory_path.is_file() or not baseline.is_dir():
        return {}
    from hmi_build_cache import inventory
    expected = json.loads(inventory_path.read_text(encoding="utf-8")).get("source_files")
    actual = inventory(baseline, sorted(p for p in baseline.rglob("*") if p.is_file()))
    if expected != actual:
        return {}
    old = contract_context(root, baseline, legacy=True)
    normal = contract_context(root, baseline)
    return {name: (baseline, component, old, normal) for name, component in previous.items()}


def expand_evidence(review):
    """Optional content-addressed evidence aliases; validate resolved evidence normally."""
    from copy import deepcopy
    review = deepcopy(review)
    catalog = review.pop("evidence_catalog", {})
    for entry in review["components"].values():
        for direction in entry["directions"].values():
            for target in direction["targets"].values():
                target["evidence"] = [catalog[item] if isinstance(item, str) else item
                                      for item in target["evidence"]]
    return review


def validate_component_links(root, workspace, source, review, *, registry=None, clean_unused=False):
    """Phase 3.3: enforce review coverage and freshness, never infer C++ semantics.

    The designer inspects real implementation and records evidence for each
    direction. Missing capabilities remain proposals, not automatic firmware edits.
    """
    import tomllib
    root, workspace, source = (Path(p).resolve() for p in (root, workspace, source))
    origin = json.loads((workspace / "origin.json").read_text(encoding="utf-8"))
    approved, lock = read_wallpaper_lock(workspace / "wallpaper.json")
    page, model = origin["page"], origin["model"]
    if (lock["page"], lock["model"]) != (page, model):
        raise ValueError("Wallpaper belongs to another page or model")
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    if page not in app["pages"]:
        raise ValueError("Phase 3 page not yet created")
    if origin.get("page_index") is not None and app["pages"].index(page) != origin["page_index"]:
        raise ValueError("Page index differs from phase 1")
    definition = source / "pages" / (page + ".page.toml")
    events = source / "pages" / (page + ".nx")
    data = tomllib.loads(definition.read_text(encoding="utf-8"))
    if [data["page"]["w"], data["page"]["h"]] != [lock["width"], lock["height"]]:
        raise ValueError("Page resolution differs from phase 2")
    background = native_background(source, page)
    if background is None or background.read_bytes() != approved.read_bytes():
        raise ValueError("Approved wallpaper not imported byte-for-byte")
    if (review["page"], review["model"], review["page_sha256"], review["events_sha256"]) != (
            page, model, _digest(definition), _digest(events)):
        raise ValueError("Component review belongs to different or modified page sources")

    current = {c["name"]: c for c in data.get("component", [])}
    if len(current) != len(data.get("component", [])):
        raise ValueError("Duplicate component names")
    changed, previous, events_changed = review_delta(workspace, source, page, current, events)
    event_components = []
    if events_changed:
        _required_text(review, "event_review")
        event_components = review["event_components"]
        if not isinstance(event_components, list) or not set(event_components) <= current.keys():
            raise ValueError("Invalid event component inventory")
        changed.update(event_components)
    if registry is not None:
        context = contract_context(root, source)
        baseline = verified_contract_baseline(root, workspace, previous)
        unaffected = page if events_changed and review.get("event_impact_complete") is True else None
        changed.update(stale_contracts(root, source, current, registry, context, baseline,
                                       unaffected, event_components))
    review = expand_evidence(review)
    supplied = review["components"]
    if not isinstance(supplied, dict) or not set(supplied) <= changed:
        raise ValueError(f"Review must cover exactly changed components: {sorted(changed)}")
    entries = dict(supplied)
    reused = []
    if registry is not None:
        if registry.get("schema") != 1 or registry.get("model") != model or registry.get("page") != page:
            raise ValueError("Contract registry belongs to another page or model")
        saved = dict(registry["components"])
        for name in sorted(changed - entries.keys()):
            record = saved.get(name)
            if record:
                try:
                    unaffected = (page if events_changed and name not in event_components
                                  and review.get("event_impact_complete") is True else None)
                    valid = reusable_contract(root, source, current[name], record, context,
                                              baseline.get(name), unaffected)
                except ValueError:
                    continue  # a missing dependency requires a fresh explicit review
                if valid:
                    entries[name] = record["contract"]
                    reused.append(name)
    if set(entries) != changed:
        raise ValueError(f"Review must cover exactly changed components: {sorted(changed - entries.keys())} require review")

    gaps = []
    for name, entry in entries.items():
        access = entry["access"]
        _required_text(entry, "purpose")
        if access not in ("LOCAL", "READ", "WRITE", "READ_WRITE"):
            raise ValueError(f"Invalid access for {name}")
        directions = {"LOCAL": (), "READ": ("read",), "WRITE": ("write",),
                      "READ_WRITE": ("read", "write")}[access]
        if set(entry["directions"]) != set(directions):
            raise ValueError(f"Incorrect review directions for {name}")
        for direction in directions:
            contract = entry["directions"][direction]
            for key in ("type", "unit", "conversion", "validity", "permissions", "safety", "confirmation"):
                _required_text(contract, key)
            if set(contract["targets"]) != set(LINK_TARGETS):
                raise ValueError(f"Missing transport review for {name}/{direction}")
            for target, result in contract["targets"].items():
                _check_link_evidence(root, target, result["evidence"])
                if result["status"] == "missing":
                    gaps.append({"component": name, "direction": direction,
                                 "target": target, "proposal": _required_text(result, "proposal")})
                elif result["status"] != "verified":
                    raise ValueError(f"Unverified access: {name}/{direction}/{target}")
    result = {"page": page, "model": model, "wallpaper_sha256": lock["sha256"],
              "reviewed_components": sorted(changed), "reused_contracts": reused,
              "missing": gaps, "status": "PROPOSALS_REQUIRED" if gaps else "SOURCE_REVIEW_COMPLETE",
              "runtime_tested": False}
    if registry is not None and not gaps:
        for name, entry in entries.items():
            entry_context = contract_entry_context(root, source, entry, context)
            saved[name] = {"signature": contract_signature(current[name], entry_context), "contract": entry}
        unused = sorted(set(saved) - current.keys())
        result["unused_contracts"] = unused
        result["removed_contracts"] = unused if clean_unused else []
        if clean_unused:
            for name in unused:
                del saved[name]
        result["contract_registry"] = {**registry, "schema": 1, "model": model, "page": page, "components": saved}
    return result


def geometry_signature(source, components, name, spec, wallpaper_sha, events_sha):
    import tomllib
    source = Path(source)
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    refs = {}
    frames = spec.get("frames", []) + [frame for track in spec.get("animations", []) for frame in track["frames"]]
    for frame in frames:
        picture = frame["picture"]
        if picture not in app.get("pictures", []):
            raise ValueError(f"Unregistered animation resource: {picture}")
        refs[picture] = _digest(source / "pictures" / (picture + ".png"))
    zone = components[spec["zone"]] if spec["kind"] == "touch" else None
    data = [wallpaper_sha, events_sha, components[name], zone, refs, spec]
    return hashlib.sha256(json.dumps(data, sort_keys=True).encode()).hexdigest()


def geometry_record_matches(source, components, name, record, wallpaper_sha, events, baseline_events=None):
    digest = event_digest(events)
    spec = record["spec"]
    signature = record["signature"]
    candidates = [digest, _digest(events)]
    if baseline_events is not None and event_digest(baseline_events) == digest:
        candidates.append(_digest(baseline_events))
    return any(signature == geometry_signature(source, components, name, spec, wallpaper_sha, value)
               for value in candidates)


def validate_design_geometry(source, review, link_report, *, registry=None, clean_unused=False, baseline_events=None):
    """Phase 3.2/3.4: use native component rectangles and registered frames.

    Measurements are explicitly supplied by the designer. This checks their
    consistency, not visual fidelity or runtime behavior (phase 4).
    """
    import tomllib
    from hmi_geometry import validate_measured_gauge
    source = Path(source)
    page = link_report["page"]
    definition = source / "pages" / (page + ".page.toml")
    if _digest(definition) != review["page_sha256"] or _digest(
            source / "pages" / (page + ".nx")) != review["events_sha256"]:
        raise ValueError("Design changed since link review")
    data = tomllib.loads(definition.read_text(encoding="utf-8"))
    width, height = data["page"]["w"], data["page"]["h"]
    components = {c["name"]: c for c in data.get("component", [])}
    events = source / "pages" / (page + ".nx")
    plan = review["geometry"]
    if plan["wallpaper_sha256"] != link_report["wallpaper_sha256"]:
        raise ValueError("Measurements belong to another wallpaper")
    required = set(link_report["reviewed_components"])
    saved = dict(registry.get("geometry", {})) if registry is not None else {}
    # A changed background, event, native rectangle or image invalidates old
    # measurements even if the native component did not change in phase 1.
    for name, record in saved.items():
        if name not in components:
            continue
        try:
            signature = geometry_record_matches(source, components, name, record,
                plan["wallpaper_sha256"], events, baseline_events)
        except (ValueError, KeyError, OSError):
            signature = None
        if not signature:
            required.add(name)
    supplied = plan["components"]
    if not isinstance(supplied, dict) or not set(supplied) <= required:
        raise ValueError("Geometry review must cover changed components")
    specs = dict(supplied)
    reused = []
    for name in sorted(required - specs.keys()):
        record = saved.get(name)
        if record:
            try:
                signature = geometry_record_matches(source, components, name, record,
                    plan["wallpaper_sha256"], events, baseline_events)
            except (ValueError, KeyError, OSError):
                continue
            if signature:
                specs[name] = record["spec"]
                reused.append(name)
    if set(specs) != required:
        raise ValueError(f"Geometry review must cover changed components: {sorted(required - specs.keys())}")
    def rect(name):
        c = components[name]
        bounds = [c[k] for k in ("x", "y", "w", "h")]
        validate_rect(bounds, width, height)
        return bounds

    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    touches = {}
    animation_count = gauge_count = 0
    def animation_frames(name, frames, destination):
        validate_rect(destination, width, height)
        measured = []
        for frame in frames:
            picture = frame["picture"]
            if picture not in app.get("pictures", []):
                raise ValueError(f"Unregistered animation resource: {picture}")
            with Image.open(source / "pictures" / (picture + ".png")) as image:
                if image.format != "PNG":
                    raise ValueError("Animation resource is not native PNG")
                validate_rect(frame["rect"], *image.size)
            if frame["rect"][2:] != destination[2:]:
                raise ValueError(f"Frame size differs from component: {name}")
            measured.append({"size": frame["rect"][2:], "pivot": frame["pivot"]})
        validate_frame_geometry(measured)

    for name, spec in specs.items():
        kind = spec["kind"]
        c = components[name]
        if kind == "nonvisual":
            _required_text(spec, "reason")
            if all(k in c for k in ("x", "y", "w", "h")):
                raise ValueError(f"Visual component classified nonvisual: {name}")
            for animation in spec.get("animations", []):
                _required_text(animation, "activation")
                period = animation["period_ms"]
                if type(period) is not int or period <= 0 or c.get("type") != "timer":
                    raise ValueError(f"Invalid timer animation cadence: {name}")
                if c.get("tim") != period:
                    raise ValueError(f"Timer cadence differs from native component: {name}")
                animation_frames(name, animation["frames"], animation["destination"])
                animation_count += 1
            continue
        if kind not in ("visual", "touch", "animation", "gauge"):
            raise ValueError(f"Unknown geometry kind: {kind}")
        bounds = rect(name)
        if c.get("type") == "gauge" and kind != "gauge":
            raise ValueError(f"Missing calibration: {name}")
        if kind == "touch":
            zone = rect(spec["zone"])
            validate_touch(bounds, zone, width, height)
            touches[spec["zone"]] = zone
        elif kind == "animation":
            animation_frames(name, spec["frames"], bounds)
            animation_count += 1
        elif kind == "gauge":
            validate_measured_gauge(spec, width, height)
            gauge_count += 1
    if registry is not None:
        for name, record in saved.items():
            spec = record["spec"]
            if name in components and name not in specs and spec["kind"] == "touch":
                zone = spec["zone"]
                if zone in components:
                    bounds = rect(name)
                    zone_bounds = rect(zone)
                    validate_touch(bounds, zone_bounds, width, height)
                    touches[zone] = zone_bounds
    zones = list(touches.items())
    for i, (name, (x, y, w, h)) in enumerate(zones):
        for other, (a, b, c, d) in zones[i+1:]:
            if x < a+c and a < x+w and y < b+d and b < y+h:
                raise ValueError(f"Touch zones overlap: {name}, {other}")
    result = {"status": "GEOMETRY_REVIEW_COMPLETE", "components": len(specs),
              "gauges": gauge_count, "animations": animation_count, "touch_zones": len(zones),
              "reused_geometry": reused, "runtime_tested": False}
    if registry is not None:
        for name, spec in specs.items():
            saved[name] = {"signature": geometry_signature(source, components, name, spec,
                plan["wallpaper_sha256"], event_digest(events)), "spec": spec}
        unused = sorted(set(saved) - components.keys())
        result["unused_geometry"] = unused
        result["removed_geometry"] = unused if clean_unused else []
        if clean_unused:
            for name in unused:
                del saved[name]
        registry["geometry"] = saved
    return result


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
    approved = None
    lock = None
    def wallpaper():
        nonlocal approved, lock
        require(wallpaper_lock is not None, "Explicit phase 2 wallpaper lock required")
        path, lock = read_wallpaper_lock(wallpaper_lock)
        with Image.open(path) as im:
            approved = im.convert("RGB")
    check("approved_wallpaper", wallpaper)
    if extracted is not None:
        def compare():
            require(approved is not None, "Wallpaper approval unavailable")
            expected = approved
            with Image.open(extracted) as actual:
                require(actual.size == expected.size, "Extracted image size mismatch")
                require(ImageChops.difference(expected, actual.convert("RGB")).getbbox() is None, "Extracted pixels differ")
        check("extracted_wallpaper", compare)
    else:
        checks["extracted_wallpaper"] = {"status": "SKIP"}
    if layout is not None:
        def load():
            data = json.loads(Path(layout).read_text(encoding="utf-8"))
            require(lock is not None, "Wallpaper approval unavailable")
            require((data["width"], data["height"]) == (lock["width"], lock["height"]), "Wrong layout dimensions")
            require(data["wallpaper_sha256"] == lock["sha256"], "Layout belongs to another wallpaper")
            return data
        def components():
            items = load()["components"]
            require(bool(items), "No components")
            names = set()
            for item in items:
                require(item["name"] not in names, "Duplicate component")
                names.add(item["name"])
                validate_rect(item["rect"], lock["width"], lock["height"])
        def touches():
            items = load()["touch_zones"]
            require(bool(items), "No touch zones")
            for item in items:
                validate_touch(item["button"], item["touch"], lock["width"], lock["height"])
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
    parser.add_argument("--wallpaper-lock", type=Path, required=True)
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

