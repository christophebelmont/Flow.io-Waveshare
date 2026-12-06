#!/usr/bin/env python3
"""Build a pair of model-specific 800x480 TFT files from ONE editable HMI source.

SAFE BY DEFAULT: without --build, print a plan and do not write anything.
Never alter the original project, release/, binary/, or the 3.5-inch pipeline.

Nextion Intelligent 5 and 7 inch panels share the artwork and page geometry,
but their TFT headers carry different model IDs (at file offset 0x2e).
Output: .pio/nextion-output/800x480/<version>/{one HMI, two TFT files}.
No OTA manifest is published until the two files are actually validated.
"""
from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[2]
VERSION = "7.0.0"
WIDTH, HEIGHT = 800, 480
CHUNK_BYTES = 64 * 1024
MAX_OTA_BYTES = 96 * CHUNK_BYTES
# nxwright (pinned in run_nextion.py) records these two device IDs in TFT
# header 1 bytes [0x2e:0x32]. They are NOT interchangeable.
MODELS = {
    "NX8048P050_011": ("NX8048P050", bytes.fromhex("883d9555")),
    "NX8048P070_011": ("NX8048P070", bytes.fromhex("a7ba27da")),
}
CANONICAL = "NX8048P050_011"


def tft_name(model: str, version: str) -> str:
    if model not in MODELS:
        raise ValueError(f"unsupported 800x480 model: {model}")
    return f"FlowIO_Nextion_{model}-{version}.tft"


def hmi_name(version: str) -> str:
    return f"FlowIO_Nextion_{CANONICAL}-{version}.HMI"


def output_dir(version: str) -> Path:
    return ROOT / ".pio" / "nextion-output" / "800x480" / version


def validate_tft(path: Path, model: str) -> dict:
    """Fail closed on mislabelled 800x480 TFT files, including renamed ones."""
    if model not in MODELS:
        raise ValueError(f"unknown model: {model}")
    data = path.read_bytes()
    if len(data) < 4096:
        raise ValueError(f"TFT suspiciously small: {path}")
    dims = struct.unpack_from("<HH", data, 0x0c)
    ident = data[0x2e:0x32]
    if dims != (WIDTH, HEIGHT):
        raise ValueError(f"{path.name}: embedded resolution {dims}, not 800x480")
    expected = MODELS[model][1]
    if ident != expected:
        raise ValueError(
            f"{path.name}: embedded device ID {ident.hex()} != {model} "
            f"({expected.hex()}); renaming a TFT does not change its target"
        )
    return {
        "model": model,
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "device_id": ident.hex(),
    }


def plan(version: str) -> str:
    return "\n".join((
        "Nextion Intelligent 800x480: one HMI source, two TFT target builds.",
        f"Source (future editable project): nextion/releases/{version}/FlowIO_Nextion_{CANONICAL}-{version}/source/",
        f"Shared HMI: {hmi_name(version)}",
        *(f"Dedicated TFT: {tft_name(model, version)} (device {device})"
          for model, (device, _) in MODELS.items()),
        f"Local ignored output: {output_dir(version).relative_to(ROOT)}/",
        "No automatic publish to binary/, releases/, OTA manifest or 3.5-inch.",
        "Use --migrate-6 --build for an explicit, graphics-preserving 6.0 -> 7.0 conversion.",
    ))


def run(*arguments: object) -> None:
    argv = [str(x) for x in arguments]
    print("[NEXTION 800x480] " + " ".join(argv), flush=True)
    subprocess.run(argv, check=True, cwd=ROOT)


def screen_of(source: Path) -> str:
    manifest = source / "app.toml"
    if not manifest.is_file():
        raise ValueError(f"missing editable app.toml: {manifest}")
    app = tomllib.loads(manifest.read_text(encoding="utf-8"))
    model = app.get("screen")
    if model not in [x[0] for x in MODELS.values()]:
        raise ValueError(f"800x480 project requires NX8048P050/P070, got {model!r}")
    if app.get("rotation", 0) not in (0, 180):
        raise ValueError("the shared 800x480 layout must be landscape (0 or 180 degrees)")
    if not app.get("pages"):
        raise ValueError("the shared source must contain native Nextion pages")
    return model


def build(args: argparse.Namespace, *, destination: Path | None = None,
          build_hmi: bool = True, runner=None, firmware_sources: dict[str, Path] | None = None) -> None:
    invoke = runner or run
    if firmware_sources is not None and (args.download or set(firmware_sources) != set(MODELS)):
        raise ValueError("Explicit local firmware requires both model-specific TFTs and no download")
    if args.migrate_6 and (args.source is not None or args.legacy_hmi is not None):
        raise ValueError("--migrate-6 cannot be combined with --source/--legacy-hmi")
    if args.migrate_6 and args.version != "7.0.0":
        raise ValueError("--migrate-6 is only supported for --version 7.0.0")
    if args.source is not None and args.legacy_hmi is not None:
        raise ValueError("provide --source OR --legacy-hmi, never both")
    if not args.version or not all(p.isdigit() for p in args.version.split(".")):
        raise ValueError("specify a numeric release version, e.g. 7.0.0")
    # Guard Editor HMI changes before building both 800x480 model targets.
    if getattr(args, "ignore_editor_sync", False):
        print("[NEXTION 800x480] Explicit force: bypassing Editor provenance only.")
    else:
        invoke(sys.executable, ROOT / "nextion/scripts/check_editor_sync.py", "--model", CANONICAL)
    nxwright = args.nxwright
    if nxwright is None:
        nxwright = ROOT / ".pio" / "nextion-nxwright-venv" / (
            "Scripts/nxwright.exe" if os.name == "nt" else "bin/nxwright"
        )
    if not nxwright.is_file():
        raise ValueError(
            f"nxwright missing at {nxwright}; first run pio run -e nextion "
            "or explicitly pass --nxwright"
        )

    source = args.source or (
        ROOT / "nextion" / "releases" / args.version / f"FlowIO_Nextion_{CANONICAL}-{args.version}" / "source"
    )
    if args.migrate_6:
        source = ROOT / "nextion" / "releases" / "6.0.0" / hmi_name("6.0.0")
    if args.legacy_hmi or args.migrate_6:
        if args.legacy_hmi:
            source = args.legacy_hmi
        # Disallow a legacy 6.0.0 HMI silently masquerading as a 7.0.0 release.
        if not args.migrate_6 and f"-{args.version}.HMI" not in source.name:
            raise ValueError("the --legacy-hmi filename must match --version")
    if not source.exists():
        raise ValueError(
            f"shared 800x480 source does not exist: {source}; "
            "the new 5/7-inch HMI has not been migrated yet"
        )
    scratch_parent = ROOT / ".pio"
    scratch_parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="nextion-800x480-", dir=scratch_parent) as tmp:
        stage = Path(tmp)
        original = stage / "shared"
        if args.legacy_hmi or args.migrate_6:
            invoke(nxwright, "extract", source.resolve(), original)
        else:
            if not source.is_dir():
                raise ValueError("--source must point to an editable nxwright folder")
            shutil.copytree(source, original)
        screen_of(original)
        results = []
        for model, (target, _) in MODELS.items():
            copy = stage / model
            shutil.copytree(original, copy)
            if screen_of(copy) != target:
                invoke(nxwright, "device", copy, "--screen", target)
            if screen_of(copy) != target:
                raise RuntimeError(f"nxwright did not set model {target}")
            invoke(nxwright, "check", copy)
            if model == CANONICAL and build_hmi:
                invoke(nxwright, "build", copy, stage / hmi_name(args.version))
            staged_tft = stage / tft_name(model, args.version)
            # Original 6.0 uses dynamic gauge .pco2 assignments on P-series.
            # The pinned nxwright gauge mapper has a narrow omission here:
            # use its official P_ENTRIES through a scoped Python wrapper,
            # preserving both runtime colours without editing Nextion code.
            nxpython = nxwright.parent / ("python.exe" if os.name == "nt" else "python")
            if not nxpython.is_file():
                raise ValueError(f"nxwright Python missing: {nxpython}")
            command = [nxpython, ROOT / "nextion/scripts/nxwright_p_gauge_compat.py",
                       "compile", copy, staged_tft]
            if firmware_sources is not None:
                command.extend(("--firmware", firmware_sources[model]))
            elif args.download:
                command.append("--download")
            invoke(*command)
            invoke(nxwright, "tft-read", staged_tft)  # checks internal integrity
            details = validate_tft(staged_tft, model)
            if details["size"] > MAX_OTA_BYTES:
                raise ValueError(
                    f"{model} TFT is {details['size']} bytes; current ESP32 "
                    f"Nextion segmented OTA can stage at most {MAX_OTA_BYTES}"
                )
            results.append(details)
        if results[0]["sha256"] == results[1]["sha256"]:
            raise ValueError("5-inch and 7-inch TFT images are identical: unsafe")
        # Only after BOTH model-specific TFTs and the one HMI are checked:
        destination = destination or output_dir(args.version)
        destination.mkdir(parents=True, exist_ok=True)
        for file in ([stage / hmi_name(args.version)] if build_hmi else []) + [
            stage / tft_name(model, args.version) for model in MODELS
        ]:
            final = destination / file.name
            temporary = final.with_name(final.name + ".nextion-tmp")
            try:
                shutil.copyfile(file, temporary)
                os.replace(temporary, final)
            finally:
                temporary.unlink(missing_ok=True)
        for result in results:
            print(f"[NEXTION 800x480] VALIDATED: {result}")
        print(f"[NEXTION 800x480] Staged locally in {destination}; "
              "NO files published for OTA.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", default=VERSION)
    parser.add_argument("--source", type=Path,
                        help="editable nxwright source folder shared by both models")
    parser.add_argument("--legacy-hmi", type=Path,
                        help="optional historical HMI: extract first, safely")
    parser.add_argument("--nxwright", type=Path, help="override pinned CLI path")
    parser.add_argument("--migrate-6", action="store_true",
                        help="explicitly extract archived shared 6.0 HMI and build 7.0 for both models, no graphical edits")
    parser.add_argument("--download", action="store_true",
                        help="allow fetching the compiler's Nextion firmware")
    parser.add_argument("--ignore-editor-sync", action="store_true",
                        help="explicit force: bypass Editor provenance, retain all build checks")
    parser.add_argument("--build", action="store_true",
                        help="explicitly compile; default is READ-ONLY plan")
    args = parser.parse_args()
    if not args.build:
        print(plan(args.version))
        return
    try:
        build(args)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as exc:
        parser.exit(2, f"ERROR: {exc}\n")


if __name__ == "__main__":
    main()

