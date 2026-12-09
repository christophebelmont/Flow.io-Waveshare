#!/usr/bin/env python3
"""Check exact Nextion HMI roundtrips and render genuine nxwright page previews.

Run ONLY inside the pinned nxwright virtualenv (provides Pillow + headless).
Nothing in the input HMI or nxwright source is ever modified.
"""
from __future__ import annotations

import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
import tomllib

from PIL import Image
from nxwright.mcp_server.headless import HeadlessSimulation


def inventory(root: Path) -> dict:
    entries = {}
    for item in sorted(root.rglob("*")):
        if not item.is_file() or "__pycache__" in item.parts:
            continue
        rel = item.relative_to(root).as_posix()
        if item.suffix == ".toml":
            value = tomllib.loads(item.read_text(encoding="utf-8"))
            if rel == "app.toml":
                # nxwright uses the chosen output HMI filename as an app label.
                # This display-only name may differ in a roundtrip.
                value.pop("name", None)
            entries[rel] = ("toml", value)
        elif item.suffix == ".nx":
            entries[rel] = ("nx", item.read_text(encoding="utf-8").replace("\r\n", "\n"))
        elif item.suffix.lower() in (".png", ".jpg", ".jpeg", ".bmp", ".gif"):
            with Image.open(item) as image:
                rgba = image.convert("RGBA")
                entries[rel] = (
                    "pixels", rgba.size,
                    hashlib.sha256(rgba.tobytes()).hexdigest())
        else:
            entries[rel] = ("bytes", hashlib.sha256(item.read_bytes()).hexdigest())
    return entries


def _canonical_text_alignment_defaults(entries: dict) -> None:
    """NXWright omits explicit xcen/ycen=1 when extracting native Editor HMI.

    Nextion text's native default is centre alignment. Only the exact value 1
    of these two fields may be normalized. All other fields and image pixels
    retain byte/semantic identity checks, and this exception is opt-in.
    """
    for path, entry in entries.items():
        if entry[0] != "toml" or not path.endswith(".page.toml"):
            continue
        data = entry[1]
        for component in data.get("component", []):
            if component.get("type") != "text":
                continue
            for key in ("xcen", "ycen"):
                if component.get(key) == 1:
                    component.pop(key)


def compare(original: Path, rebuilt: Path,
            *, canonical_text_center_defaults: bool = False) -> None:
    a, b = inventory(original), inventory(rebuilt)
    if canonical_text_center_defaults:
        _canonical_text_alignment_defaults(a)
        _canonical_text_alignment_defaults(b)
    missing = sorted(a.keys() ^ b.keys())
    changed = sorted(name for name in a.keys() & b.keys() if a[name] != b[name])
    if missing or changed:
        raise RuntimeError(
            f"Roundtrip is not lossless: files added/removed={missing}, "
            f"changed data={changed}")
    print(f"[HMI MASTER] Roundtrip source equivalence verified: {len(a)} items")


def render(source: Path, output: Path, model: str, page_name=None) -> None:
    app = tomllib.loads((source / "app.toml").read_text(encoding="utf-8"))
    pages = app.get("pages")
    expected = (480, 320) if model == "NX4832K035_011" else (800, 480)
    if not isinstance(pages, list) or not pages:
        raise RuntimeError("HMI has no valid page list")
    if page_name is not None:
        if page_name not in pages:
            raise ValueError(f"Unknown page: {page_name}")
        pages = [page_name]
    output.mkdir(parents=True, exist_ok=True)
    records = []
    for page in pages:
        if not isinstance(page, str) or not re.fullmatch(r"[a-zA-Z0-9_-]+", page):
            raise RuntimeError(f"Invalid Nextion page: {page!r}")
        sim = HeadlessSimulation(source, page=page)
        try:
            screenshot = sim.screen(picture=True)
            content = screenshot.get("png")
            if screenshot.get("page") != page or not isinstance(content, bytes):
                raise RuntimeError(f"Invalid screenshot of {page}")
            with Image.open(BytesIO(content)) as im:
                im.load()
                if im.size != expected:
                    raise RuntimeError(f"{page}: screenshot {im.size} != {expected}")
            path = output / f"{model}-{page}.png"
            path.write_bytes(content)
            records.append({"page": page, "name": path.name,
                            "sha256": hashlib.sha256(content).hexdigest()})
            print(f"[HMI MASTER] Native preview: {path.name}", flush=True)
        finally:
            sim.stop()
    # Capture an actual all-ON state of the native switch page, not a
    # hand-composited preview from the historical source-first renderer.
    if page_name is None and model == "NX4832K035_011" and "pageHomeSwtch" in pages:
        sim = HeadlessSimulation(source, page="pageHomeSwtch")
        try:
            sim.send("globals.vaStates.val=1662")
            sim.send("click bUpdateBt,1")
            switches = ["btPHPump", "btCHLPump", "btAuto", "btAutoPH",
                        "btAutoORP", "btWinter", "btRobot", "btLight"]
            assert all(sim.values([name + ".val"])[name + ".val"] == 1 for name in switches)
            png = sim.screen(picture=True)["png"]
            path = output / f"{model}-pageHomeSwtch-allON.png"
            path.write_bytes(png)
        finally:
            sim.stop()
    (output / f"{model}-pages.json").write_text(
        json.dumps({"model": model, "pages": records}, indent=2) + "\n",
        encoding="utf-8")


def runtime(source: Path, output: Path, model: str, page: str, scenario: Path):
    """Run declared simulator scenarios using the native component geometry.

    The designer supplies semantic inputs/expected outputs and measured masks.
    No state, coordinate, protocol command or gauge calibration is invented.
    """
    from PIL import ImageChops, ImageDraw
    from hmi_geometry import validate_rect, observed_marker_tip, validate_measured_gauge
    data = json.loads(scenario.read_text(encoding="utf-8"))
    if (data["model"], data["page"]) != (model, page) or not data["cases"]:
        raise ValueError("Runtime scenario belongs to another page or is empty")
    definition = tomllib.loads((source / "pages" / (page + ".page.toml")).read_text(encoding="utf-8"))
    size = (definition["page"]["w"], definition["page"]["h"])
    components = {c["name"]: c for c in definition.get("component", [])}
    output.mkdir(parents=True, exist_ok=False)
    images = {}
    results = {}
    gauges = data.get("gauges", {})
    observations = {name: [] for name in gauges}
    def rectangle(value):
        if isinstance(value, str):
            c = components[value]
            value = [c[k] for k in ("x", "y", "w", "h")]
        validate_rect(value, *size)
        x, y, w, h = value
        return x, y, x+w, y+h
    sim = HeadlessSimulation(source, page=page)
    try:
        for case in data["cases"]:
            name = case["name"]
            if not re.fullmatch(r"[A-Za-z0-9_-]+", name) or name in images:
                raise ValueError("Invalid or duplicate runtime case")
            if "start_page" in case:
                sim.send("page " + case["start_page"])
                if sim.screen(False)["page"] != case["start_page"]:
                    raise RuntimeError(f"{name}: wrong initial page")
            start = sim.log()
            offset = start[-1]["number"] if start else 0
            for item in case.get("steps", []):
                if set(item) == {"send"}:
                    sim.send(item["send"])
                elif set(item) == {"wait_ms"} and type(item["wait_ms"]) is int and 0 <= item["wait_ms"] <= 10000:
                    sim.wait(item["wait_ms"])
                elif set(item) == {"touch"}:
                    x, y, x2, y2 = rectangle(item["touch"])
                    sim.press((x+x2)//2, (y+y2)//2)
                    sim.release()
                else:
                    raise ValueError("Unknown simulator step")
            expected = case.get("values", {})
            if expected and sim.values(list(expected)) != expected:
                raise RuntimeError(f"{name}: runtime values differ")
            lines = [entry["line"] for entry in sim.log(after=offset)]
            if any(line not in lines for line in case.get("serial", [])):
                raise RuntimeError(f"{name}: expected serial output missing")
            frame = sim.screen()
            if frame["page"] != case.get("expected_page", page):
                raise RuntimeError(f"{name}: unexpected page")
            image = Image.open(BytesIO(frame["png"])).convert("RGB")
            if image.size != size:
                raise RuntimeError("Unexpected runtime screen dimensions")
            for check in case.get("pixels", []):
                old = images[check["against"]]
                diff = ImageChops.difference(old, image)
                if "outside" in check:
                    mask = Image.new("L", size, 255)
                    draw = ImageDraw.Draw(mask)
                    for region in check["outside"]:
                        x, y, x2, y2 = rectangle(region)
                        draw.rectangle((x,y,x2-1,y2-1), fill=0)
                    bbox = ImageChops.multiply(diff, mask.convert("RGB")).getbbox()
                    if bbox:
                        raise RuntimeError(f"{name}: static pixels changed outside approved regions: {bbox}")
                else:
                    bbox = diff.crop(rectangle(check["region"])).getbbox()
                    if bool(bbox) != check["changed"]:
                        raise RuntimeError(f"{name}: unexpected pixel state in {check['region']}")
            for sample in case.get("gauge_samples", []):
                gauge = gauges[sample["gauge"]]
                tip = observed_marker_tip(image, gauge["marker_rect"], gauge["marker_rgb"])
                observations[sample["gauge"]].append(dict(value=sample["value"], tip=tip, capture=name))
            path = output / (name + ".png")
            image.save(path)
            images[name] = image
            results[name] = hashlib.sha256(path.read_bytes()).hexdigest()
        for gauge_name, gauge in gauges.items():
            validate_measured_gauge({**gauge, "samples": observations[gauge_name]}, *size)
        (output / "runtime-report.json").write_text(json.dumps(
            dict(status="RUNTIME_SCENARIOS_PASSED", model=model, page=page,
                 scenario_sha256=hashlib.sha256(scenario.read_bytes()).hexdigest(),
                 captures=results, gauge_observations=observations), indent=2) + "\n", encoding="utf-8")
        print(f"[NEXTION HMI] {len(results)} scénarios dynamiques vérifiés")
    finally:
        sim.stop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    check = sub.add_parser("compare")
    check.add_argument("original", type=Path)
    check.add_argument("rebuilt", type=Path)
    check.add_argument("--canonical-text-center-defaults", action="store_true")
    preview = sub.add_parser("preview")
    preview.add_argument("source", type=Path)
    preview.add_argument("output", type=Path)
    preview.add_argument("--model", required=True)
    preview.add_argument("--page")
    dynamic = sub.add_parser("runtime")
    dynamic.add_argument("source", type=Path)
    dynamic.add_argument("output", type=Path)
    dynamic.add_argument("--model", required=True)
    dynamic.add_argument("--page", required=True)
    dynamic.add_argument("--scenario", type=Path, required=True)
    args = parser.parse_args()
    if args.action == "compare":
        compare(args.original, args.rebuilt,
                canonical_text_center_defaults=args.canonical_text_center_defaults)
    elif args.action == "runtime":
        runtime(args.source, args.output, args.model, args.page, args.scenario)
    else:
        render(args.source, args.output, args.model, args.page)


if __name__ == "__main__":
    main()

