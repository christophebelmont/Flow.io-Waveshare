#!/usr/bin/env python3
"""Compare real nxwright HMI/TFT builds and PNG simulations across OS.

Collect on each CI runner, then compare the uploaded artifacts on Linux.
Do not treat host-font pixel changes or binary timestamps as bit-identical:
record SHA-256 differences, enforce hardware identity/size and bound visual
differences. This never edits HMI/TFT sources or tracked Nextion releases.
"""
from __future__ import annotations

import argparse
import hashlib
import itertools
import json
from pathlib import Path
import platform
import shutil
import struct
import sys

from PIL import Image, ImageChops, __version__ as pillow_version

ROOT = Path(__file__).resolve().parents[1]
VERSION = "7.0.0"
OS_NAMES = ("ubuntu-latest", "windows-latest", "macos-latest")
SMALL_MODEL = "NX4832K035_011"
SMALL_ID = bytes.fromhex("be24d31b")
MODEL_IDS = {"NX8048P050_011": bytes.fromhex("883d9555"),
             "NX8048P070_011": bytes.fromhex("a7ba27da")}
ARTIFACTS = {
    "HMI/035": f"FlowIO_Nextion_NX4832K035_011-{VERSION}.HMI",
    "TFT/035": f"FlowIO_Nextion_NX4832K035_011-{VERSION}.tft",
    "HMI/800": f"FlowIO_Nextion_NX8048P050_011-{VERSION}.HMI",
    "TFT/050": f"FlowIO_Nextion_NX8048P050_011-{VERSION}.tft",
    "TFT/070": f"FlowIO_Nextion_NX8048P070_011-{VERSION}.tft",
}
SMALL_PAGES = ("globals", "pageHome", "pageHomeSwtch", "pageCfgMenu", "pageAlarms",
               "pageReboot", "pageKeyPad", "pageKeyBoard", "pageHomeSwtch-allON")
LARGE_PAGES = ("globals", "Splash", "pageHome", "pageCfgMenu", "pageReboot",
               "pageKeyBoard", "pageKeyPad", "pageAlarms", "pageHelp", "page09", "pageHomeAnim")


def sha(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def artifact_details(path: Path, label: str) -> dict:
    if not path.is_file() or path.stat().st_size < 4096:
        raise RuntimeError(f"Missing/invalid built {label}: {path}")
    result = {"size": path.stat().st_size, "sha256": sha(path)}
    if label.startswith("TFT/"):
        model = SMALL_MODEL if label.endswith("035") else ("NX8048P050_011" if label.endswith("050") else "NX8048P070_011")
        expected_id = SMALL_ID if model == SMALL_MODEL else MODEL_IDS[model]
        expected_resolution = (480, 320) if model == SMALL_MODEL else (800, 480)
        with path.open("rb") as stream:
            header = stream.read(0x32)
        dimensions = struct.unpack_from("<HH", header, 0x0c)
        if dimensions != expected_resolution or header[0x2e:0x32] != expected_id:
            raise RuntimeError(f"{label}: wrong embedded Nextion identity or resolution")
        result["resolution"] = list(dimensions)
        result["device_id"] = header[0x2e:0x32].hex()
    return result


def preview_paths(output: Path) -> dict[str, Path]:
    found = {}
    for label, model, pages in (("035", "NX4832K035_011", SMALL_PAGES),
                                ("800", "NX8048P050_011", LARGE_PAGES)):
        directory = output / model / VERSION / "hmi-master-pages"
        for page in pages:
            found[f"{label}/{page}"] = directory / f"{model}-{page}.png"
    return found


def collect(root: Path, os_name: str, destination: Path) -> None:
    if os_name not in OS_NAMES:
        raise ValueError(f"Unexpected OS identifier: {os_name}")
    build_dir = root / ".pio" / "nextion-output"
    dest = destination / os_name
    dest.mkdir(parents=True, exist_ok=True)
    records = {key: artifact_details(root / "nextion/releases" / VERSION / name, key)
               for key, name in ARTIFACTS.items()}
    images = {}
    for name, path in preview_paths(build_dir).items():
        if not path.is_file():
            raise RuntimeError(f"Missing real nxwright preview: {path}")
        with Image.open(path) as im:
            im.load()
            expected = (480, 320) if name.startswith("035/") else (800, 480)
            if im.size != expected:
                raise RuntimeError(f"{name}: screenshot {im.size} != {expected}")
            rgb = im.convert("RGB")
            # Legacy globals/Splash and the obsolete pageHelp may legitimately
            # render black. Every active Home, Config, Alarms, Reboot, switch
            # and keyboard page must still contain visible, nonzero pixels.
            empty_allowed = {"035/globals", "800/globals", "800/Splash", "800/pageHelp", "800/page09"}
            if rgb.getbbox() is None and name not in empty_allowed:
                raise RuntimeError(f"{name}: blank active-page screenshot")
            dst = dest / "previews" / f"{name}.png"
            dst.parent.mkdir(parents=True, exist_ok=True)
            rgb.save(dst)
            images[name] = {"size": list(rgb.size), "sha256": sha(dst),
                            "path": dst.relative_to(dest).as_posix()}
    manifest = json.loads((root / "binary/manifest.json").read_text(encoding="utf-8"))
    entries = [entry for entry in manifest.get("artifacts", {}).get("nextion", [])
               if entry.get("version") == VERSION]
    models = {entry.get("display_compatibility") for entry in entries}
    if len(entries) != 3 or models != {"NX4832K035_011", *MODEL_IDS}:
        raise RuntimeError(f"Published manifest has wrong Nextion models: {models}")
    for entry in entries:
        path = root / "binary" / entry["path"]
        canonical = root / "nextion/releases" / VERSION / entry["path"]
        if sha(path) != sha(canonical) or sha(path) != entry["sha256"] or path.stat().st_size != entry["size"]:
            raise RuntimeError(f"Manifest or exported TFT mismatch: {path}")
    report = {
        "os": os_name, "python": platform.python_version(),
        "pillow": pillow_version, "nxwright_version_source": "e9443a409cc9deb866db7486854fa962d382accc",
        "artifacts": records, "previews": images,
    }
    (dest / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"PASS: collected {len(records)} actual HMI/TFT and "
          f"{len(images)} rendered pages on {os_name}")


def compare(source: Path, names: tuple[str, ...], *, pixel_limit: float = 0.10,
            size_limit: float = 0.15) -> dict:
    if len(set(names)) != len(names) or len(names) < 2:
        raise ValueError("Compare at least two unique operating systems")
    reports = {}
    for name in names:
        if name not in OS_NAMES:
            raise ValueError(f"Unsupported OS: {name}")
        report = json.loads((source / name / "report.json").read_text(encoding="utf-8"))
        if report["os"] != name or set(report["artifacts"]) != set(ARTIFACTS) \
                or set(report["previews"]) != set(preview_paths(Path("."))):
            raise RuntimeError(f"Missing or mismatched report data for {name}")
        if not report["python"].startswith("3.13.") or report["pillow"] != "13.0.0":
            raise RuntimeError(f"Non-parity interpreter/dependency on {name}: "
                               f"Python={report['python']}, Pillow={report['pillow']}")
        reports[name] = report

    findings, failures = [], []
    for left, right in itertools.combinations(names, 2):
        for key in ARTIFACTS:
            a = reports[left]["artifacts"][key]
            b = reports[right]["artifacts"][key]
            if a.get("device_id") != b.get("device_id") or \
                    a.get("resolution") != b.get("resolution"):
                failures.append(f"{left}/{right} {key}: different hardware identity")
            delta = abs(a["size"] - b["size"]) / max(a["size"], b["size"])
            findings.append(f"{left} vs {right}: {key} "
                            f"sha-equal={a['sha256'] == b['sha256']} "
                            f"size-delta={delta:.2%}")
            if delta > size_limit:
                failures.append(f"{left}/{right} {key}: build size delta {delta:.2%}")
        for page in reports[left]["previews"]:
            a = reports[left]["previews"][page]
            b = reports[right]["previews"][page]
            pa = source / left / a["path"]
            pb = source / right / b["path"]
            with Image.open(pa) as ia, Image.open(pb) as ib:
                if ia.size != ib.size or ia.mode != ib.mode:
                    failures.append(f"{left}/{right} {page}: preview format changed")
                    continue
                if a["sha256"] == b["sha256"]:
                    changed = 0.0
                else:
                    diff = ImageChops.difference(ia.convert("RGB"), ib.convert("RGB"))
                    r, g, blue = diff.split()
                    nonzero = ImageChops.lighter(r, ImageChops.lighter(g, blue))
                    count = nonzero.width * nonzero.height - nonzero.histogram()[0]
                    changed = count / (nonzero.width * nonzero.height)
                findings.append(f"{left} vs {right}: {page} changed-pixels={changed:.2%}")
                if changed > pixel_limit:
                    failures.append(f"{left}/{right} {page}: changed-pixels {changed:.2%}")
    result = {"hosts": list(names), "binary_size_tolerance": size_limit,
              "preview_pixel_tolerance": pixel_limit, "comparisons": findings,
              "failures": failures}
    (source / "parity-report.json").write_text(
        json.dumps(result, indent=2) + "\n", encoding="utf-8")
    (source / "parity-report.md").write_text(
        "# Cross-OS Nextion HMI/TFT + simulator PNG comparison\n\n"
        "Different OS fonts/binary timestamps may change hashes: identity and "
        "bounded visual differences are checked instead of pretending bitwise "
        "equality. **This does not replace the strict built-in reference check "
        "or a physical Nextion test.**\n\n"
        + "\n".join(f"- {entry}" for entry in findings)
        + "\n\n## Failures\n" + ("\n".join(f"- {f}" for f in failures)
                               if failures else "None") + "\n", encoding="utf-8")
    if failures:
        raise RuntimeError("Cross-OS Nextion mismatch: " + "; ".join(failures))
    print(f"PASS: {len(findings)} cross-OS binary/visual comparisons; "
          "hardware identities stable, all differences within tolerances")
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    write = commands.add_parser("collect")
    write.add_argument("--root", type=Path, default=ROOT)
    write.add_argument("--os", required=True, choices=OS_NAMES)
    write.add_argument("--output", type=Path, required=True)
    check = commands.add_parser("compare")
    check.add_argument("--input", type=Path, required=True)
    check.add_argument("--os", nargs="+", required=True, choices=OS_NAMES)
    args = parser.parse_args()
    if args.command == "collect":
        collect(args.root, args.os, args.output)
    else:
        compare(args.input, tuple(args.os))


if __name__ == "__main__":
    main()
