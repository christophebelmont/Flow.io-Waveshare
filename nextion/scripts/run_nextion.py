#!/usr/bin/env python3
"""Single PlatformIO Nextion pipeline: nxwright HMI/TFT or quick TFT manifest.

Use from the repository root:
  pio run -e nextion                 # extract the official HMI, validate/build 3 TFTs
  pio run -e nextion -t sync         # same HMI-authoritative pipeline
  pio run -e nextion -t force        # rebuild all three models, bypass provenance/cache
  pio run -e nextion -t manifest     # no compile: just TFT copy + manifest

Builds two HMI source families (480x320 and 800x480) with independent verified
caches and exports all three model-specific TFTs into binary/manifest.json.
The HMI is the sole official source; nxwright source trees are derived from it.
Normal builds never regenerate or replace native artwork from Python renderers.
ChatGPT edits a staged HMI extraction and explicitly rebuilds a new official HMI.
No mode flashes hardware. Successful local builds automatically commit and push
only verified Nextion files to the current branch of the configured GitHub fork.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import venv


ROOT = Path(__file__).resolve().parents[2]
VERSION = "7.0.0"
MODEL = "NX4832K035_011"
SOURCE = ROOT / "nextion" / "releases" / VERSION / f"FlowIO_Nextion_{MODEL}-{VERSION}" / "source"
LARGE_MODEL = "NX8048P050_011"
RELEASE = ROOT / "nextion" / "releases" / VERSION
HMI_NAME = f"FlowIO_Nextion_{MODEL}-{VERSION}.HMI"
TFT_NAME = f"FlowIO_Nextion_{MODEL}-{VERSION}.tft"
# Match the HMI name exactly, changing only the extension.
# Each HMI contains several Nextion pages. Today only the pageHome preview
# is rendered, so its page name MUST appear in its PNG filename.
# Future page renderers can use the same naming rule for pageAlarms, etc.
PREVIEW_PAGE = "pageHome"
PREVIEW_NAME = f"{Path(HMI_NAME).stem}-{PREVIEW_PAGE}.png"
SWITCH_PREVIEW_NAME = f"{Path(HMI_NAME).stem}-pageHomeSwtch.png"
SWITCH_ALL_ON_PREVIEW_NAME = f"{Path(HMI_NAME).stem}-pageHomeSwtch-allON.png"
CONFIG_PREVIEW_NAME = f"{Path(HMI_NAME).stem}-pageCfgMenu.png"
ALARMS_PREVIEW_NAME = f"{Path(HMI_NAME).stem}-pageAlarms.png"
REBOOT_PREVIEW_NAME = f"{Path(HMI_NAME).stem}-pageReboot.png"
NXWRIGHT_COMMIT = "e9443a409cc9deb866db7486854fa962d382accc"
VENV = ROOT / ".pio" / "nextion-nxwright-venv"
# All regular build outputs are ignored by Git. Tracked releases/previews and
# the source picture atlas are modified only by an explicit release promotion.
OUTPUT = ROOT / ".pio" / "nextion-output"
# Keep each screen's preview in an isolated model/version path. This can
# coexist with NX8048P050/NX8048P070 previews when their builds are added.
PREVIEW_OUTPUT = OUTPUT / MODEL / VERSION / PREVIEW_NAME
LEGACY_PREVIEWS = (
    ROOT / "binary" / "nextion-preview.png",
    OUTPUT / "preview.png",
    OUTPUT / MODEL / VERSION / "preview.png",
    OUTPUT / MODEL / VERSION / Path(HMI_NAME).with_suffix(".png").name,
)


def cleanup_legacy_previews() -> None:
    """Remove obsolete preview copies, never the canonical per-model file."""
    for old in LEGACY_PREVIEWS:
        old.unlink(missing_ok=True)


def execute(*argv: str) -> None:
    print("[NEXTION] " + " ".join(str(arg) for arg in argv), flush=True)
    subprocess.run([str(x) for x in argv], cwd=ROOT, check=True)


def check_source() -> None:
    app = SOURCE / "app.toml"
    home = SOURCE / "pages" / "pageHome.nx"
    if not app.is_file() or not home.is_file():
        raise RuntimeError(f"Nextion nxwright sources not found: {SOURCE}")
    text = app.read_text(encoding="utf-8")
    # Never label one page with another page's name.
    import tomllib
    if PREVIEW_PAGE not in tomllib.loads(text).get("pages", []):
        raise RuntimeError(f"Nextion preview page missing in app.toml: {PREVIEW_PAGE}")
    if not re.search(r'(?m)^screen\s*=\s*"NX4832K035"\s*$', text):
        raise RuntimeError("Only NX4832K035 Nextion 480x320 is supported")
    if not re.search(r'(?m)^rotation\s*=\s*90\s*$', text):
        raise RuntimeError("Expected 90-degree orientation for NX4832K035")
    # Keep version fixed until a reviewed upstream PR.
    ini = (ROOT / "platformio.ini").read_text(encoding="utf-8")
    if not re.search(r'(?m)^nextion_firmware_version\s*=\s*[^\r\n]*7\.0\.0', ini):
        raise RuntimeError("platformio.ini no longer selects Nextion 7.0.0")


def nxwright_path() -> Path:
    """Install pinned nxwright once into a separate .pio venv; not ESP32's Python.

    The first compilation needs network access for GitHub and Nextion Editor
    firmware (--download); subsequent runs reuse the isolated environment.
    The manifest-only target does not create or inspect this environment.
    """
    exe = VENV / ("Scripts/nxwright.exe" if os.name == "nt" else "bin/nxwright")
    if exe.is_file():
        return exe

    if sys.version_info < (3, 11):
        raise RuntimeError("nxwright needs Python 3.11+; update your PlatformIO Python")
    VENV.parent.mkdir(parents=True, exist_ok=True)
    print("[NEXTION] First use: installing pinned nxwright in .pio/nextion-nxwright-venv", flush=True)
    venv.EnvBuilder(with_pip=True).create(VENV)
    py = VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    execute(str(py), "-m", "pip", "install", "--no-cache-dir",
            f"git+https://github.com/nixiewright/nxwright.git@{NXWRIGHT_COMMIT}")
    if not exe.is_file():
        raise RuntimeError("nxwright installation completed but CLI is missing")
    return exe


def publish_file(staged: Path, destination: Path) -> None:
    if not staged.is_file() or staged.stat().st_size < 4096:
        raise RuntimeError(f"Nextion file is missing or unexpectedly small: {staged}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    # Copy to the same directory first, then replace atomically (also on Windows).
    temporary = destination.with_name(destination.name + ".nextion-tmp")
    try:
        shutil.copyfile(staged, temporary)
        os.replace(temporary, destination)
    finally:
        if temporary.exists():
            temporary.unlink()


def refresh_manifest(tft_source: Path | None = None,
                     large_tft_dir: Path | None = None) -> None:
    helper = ROOT / "nextion" / "scripts" / "refresh_nextion_manifest.py"
    arguments = ["--tft-source", str(tft_source)] if tft_source else []
    if large_tft_dir is not None:
        arguments += ["--large-tft-dir", str(large_tft_dir)]
    execute(sys.executable, str(helper), *arguments)
    print("[NEXTION] Done: ignored binary/TFT and binary/manifest.json updated.", flush=True)


# Cache only successful, verified outputs; a missing/edited artifact is a miss.
# Set FLOW_NEXTION_FORCE_BUILD=1 for release validation or diagnostics.
CACHE_RECORD = OUTPUT / "nxwright-build-cache.json"


def large_source_path() -> Path:
    return ROOT / "nextion" / "releases" / VERSION / f"FlowIO_Nextion_{LARGE_MODEL}-{VERSION}" / "source"


def _input_fingerprint(source: Path | None = None) -> str:
    digest = hashlib.sha256()
    roots = (
        source if source is not None else SOURCE,
        ROOT / "nextion" / "scripts",
        ROOT / "nextion" / "assets",
        ROOT / "scripts" / "tests" / "test_nextion_wifi_rssi.py",
        ROOT / "data" / "webinterface" / "logo-flowio.png",
        ROOT / "platformio.ini",
        ROOT / "src/Modules/HMIModule/Drivers/NextionDriver.cpp",
        ROOT / "scripts/export_binaries.py",
        *([ROOT / "nextion/releases/6.0.0" /
           f"FlowIO_Nextion_{LARGE_MODEL}-6.0.0.HMI"]
          if source is not None else []),
    )
    digest.update(NXWRIGHT_COMMIT.encode("ascii"))
    digest.update(sys.platform.encode("utf-8"))
    for entry in roots:
        if entry.is_dir():
            paths = sorted(p for p in entry.rglob("*") if p.is_file() and
                           "__pycache__" not in p.parts and p.suffix != ".pyc")
        elif entry.is_file():
            paths = [entry]
        else:
            paths = []
        for path in paths:
            digest.update(path.relative_to(ROOT).as_posix().encode("utf-8"))
            digest.update(hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def _output_paths() -> list[Path]:
    return [
        OUTPUT / HMI_NAME, OUTPUT / TFT_NAME, OUTPUT / "picture-0003.png",
        PREVIEW_OUTPUT,
        *[PREVIEW_OUTPUT.parent / name for name in (
            SWITCH_PREVIEW_NAME, SWITCH_ALL_ON_PREVIEW_NAME,
            CONFIG_PREVIEW_NAME, ALARMS_PREVIEW_NAME, REBOOT_PREVIEW_NAME
        )],
    ]


def _sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _force_requested() -> bool:
    return os.getenv("FLOW_NEXTION_FORCE_BUILD", "").lower() in ("1", "yes", "true", "on")


def _large_cache_record() -> Path:
    import build_nextion_800x480 as dual
    return dual.output_dir(VERSION) / "nxwright-build-cache.json"


def _large_output_paths() -> list[Path]:
    import build_nextion_800x480 as dual
    built = dual.output_dir(VERSION)
    preview = built / "previews"
    return [
        built / dual.hmi_name(VERSION),
        *(built / dual.tft_name(model, VERSION) for model in dual.MODELS),
        preview / "comparison.json", preview / "source-code-identity.json",
        *(preview / VERSION / f"{VERSION}-{page}.png" for page in
          ("globals", "Splash", "pageHome", "pageCfgMenu", "pageReboot",
           "pageKeyBoard", "pageKeyPad", "pageAlarms", "pageHelp")),
        preview / "wifi-rssi-5-levels.png",
        *(preview / "ui-assets" / name for name in
          ("colored-temperature-icons-source-composite.png",
           "config-full-width-browse-rows-source-composite.png",
           "alarms-full-width-browse-rows-source-composite.png",
           "footer-native-all-borders-complete.png")),
        *(preview / "wifi-monochrome" / f"pageHome-wifi-{level}.png"
          for level in range(5)),
    ]


def _cache_valid(record_path: Path, paths: list[Path], fingerprint: str) -> bool:
    try:
        record = json.loads(record_path.read_text(encoding="utf-8"))
        if record.get("inputs") != fingerprint:
            return False
        return all(path.is_file() and path.stat().st_size > 0
                   and record["outputs"].get(path.relative_to(OUTPUT).as_posix()) == _sha(path)
                   for path in paths)
    except (OSError, ValueError, KeyError, TypeError, AttributeError, RuntimeError):
        return False


def _write_cache(record_path: Path, paths: list[Path], fingerprint: str) -> None:
    record = {
        "inputs": fingerprint,
        "outputs": {path.relative_to(OUTPUT).as_posix(): _sha(path) for path in paths},
    }
    record_path.parent.mkdir(parents=True, exist_ok=True)
    temporary = record_path.with_suffix(".tmp")
    temporary.write_text(json.dumps(record, sort_keys=True) + "\n", encoding="utf-8")
    os.replace(temporary, record_path)


def _reuse_verified_build(fingerprint: str) -> bool:
    return not _force_requested() and _cache_valid(CACHE_RECORD, _output_paths(), fingerprint)


def _record_verified_build(fingerprint: str) -> None:
    _write_cache(CACHE_RECORD, _output_paths(), fingerprint)


def compile_nextion(*, refresh: bool = True, force: bool = False) -> None:
    check_source()
    fingerprint = _input_fingerprint()
    if not force and _reuse_verified_build(fingerprint):
        print('[NEXTION 480x320] cache hit: verified HMI/TFT/previews unchanged', flush=True)
        if refresh:
            refresh_manifest(OUTPUT / TFT_NAME)
        return
    CACHE_RECORD.unlink(missing_ok=True)
    print('[NEXTION 480x320] cache miss: performing complete checked build', flush=True)
    # Fast host-side checks protect legacy IDs, Home wake redraw,
    # packed turbine atlas and live outdoor-temperature layout.
    for test_name in (
        "test_nextion_pillow_compat.py",
        "test_nextion_wake.py",
        "test_nextion_animation.py",
        "test_nextion_gauges.py",
        "test_nextion_picture_refs.py",
        "test_nextion_page_navigation.py",
        "test_nextion_outdoor_temp.py",
        "test_nextion_footer_touch.py",
        "test_nextion_doser_animation.py",
        "test_nextion_approved_home_layout.py",
    ):
        execute(sys.executable, str(ROOT / "nextion" / "scripts" / test_name))
    # Keep ESP32 RSSI packing and the Home atlas in sync during LOCAL builds,
    # not just in GitHub CI; otherwise a stale Wi-Fi test can break CI later.
    execute(sys.executable, str(ROOT / "scripts/tests/test_nextion_wifi_rssi.py"))
    nx = nxwright_path()
    python = VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    # Check Windows/macOS Arial + Linux DejaVu in the same interpreter
    # used by the graphic renderers, before creating any NX source artwork.
    execute(str(python), str(ROOT / "nextion/scripts/test_nextion_font_portability.py"))
    renderer = ROOT / "nextion/scripts/render_nx_home.py"
    OUTPUT.mkdir(parents=True, exist_ok=True)
    (ROOT / ".pio").mkdir(exist_ok=True)
    # Rendering into SOURCE used to dirty tracked picture-0003.png after every
    # local build; likewise writing to nextion/releases or preview.png made
    # git pull impossible. Copy the complete editable source into .pio first.
    with tempfile.TemporaryDirectory(prefix="nextion-build-", dir=ROOT / ".pio") as folder:
        scratch = Path(folder)
        work_source = scratch / "source"
        shutil.copytree(SOURCE, work_source)
        work_preview = scratch / PREVIEW_NAME
        work_switch_preview = scratch / SWITCH_PREVIEW_NAME
        work_switch_all_on_preview = scratch / SWITCH_ALL_ON_PREVIEW_NAME
        work_config_preview = scratch / CONFIG_PREVIEW_NAME
        work_alarms_preview = scratch / ALARMS_PREVIEW_NAME
        work_reboot_preview = scratch / REBOOT_PREVIEW_NAME
        staged_hmi = scratch / HMI_NAME
        staged_tft = scratch / TFT_NAME
        readback = scratch / "hmi-check"

        execute(str(python), str(renderer), "--source", str(work_source),
                "--preview", str(work_preview))
        # Generate the 3D icons of pageHomeSwtch in the isolated build copy.
        execute(str(python), str(ROOT / "nextion/scripts/render_nx_switches.py"),
                "--source", str(work_source),
                "--preview", str(work_switch_preview),
                "--preview-on", str(work_switch_all_on_preview))
        # Check real native ON/OFF sprites and both mixed/all-ON previews.
        execute(str(python), str(ROOT / "nextion/scripts/test_nextion_switch_preview.py"),
                "--source", str(work_source), "--preview", str(work_switch_preview),
                "--preview-on", str(work_switch_all_on_preview))
        # Generate genuine pageCfgMenu pictures and check their touch/layout contract.
        execute(str(python), str(ROOT / "nextion/scripts/render_nx_config.py"),
                "--source", str(work_source), "--preview", str(work_config_preview))
        execute(str(python), str(ROOT / "nextion/scripts/test_nextion_cfg_preview.py"),
                "--source", str(work_source), "--preview", str(work_config_preview))
        # Reuse Config's exact 3D rows/footer for alarm presentation, while
        # preserving native alarm severity colours and acknowledgement routing.
        execute(str(python), str(ROOT / "nextion/scripts/render_nx_alarms.py"),
                "--source", str(work_source),
                "--preview", str(work_alarms_preview))
        execute(str(python), str(ROOT / "nextion/scripts/test_nextion_alarms_preview.py"),
                "--source", str(work_source), "--preview", str(work_alarms_preview))
        # Render the 3D reboot/cancel display with native picture IDs 59-61.
        execute(str(python), str(ROOT / "nextion/scripts/render_nx_reboot.py"),
                "--source", str(work_source),
                "--preview", str(work_reboot_preview))
        execute(str(python), str(ROOT / "nextion/scripts/test_nextion_reboot_preview.py"),
                "--source", str(work_source), "--preview", str(work_reboot_preview))
        # Never ship graphical changes without checking the generated PNG.
        execute(str(python), str(ROOT / "nextion/scripts/test_nextion_preview_layout.py"),
                "--preview", str(work_preview))
        execute(str(python), str(ROOT / "nextion/scripts/test_nextion_turbine_3d.py"),
                "--atlas", str(work_source / "pictures" / "picture-0003.png"))
        execute(str(nx), "check", str(work_source))
        execute(str(nx), "build", str(work_source), str(staged_hmi), "--no-lock")
        # Validate the rebuilt HMI can be extracted, unlike the old .pa/.i patch.
        execute(str(nx), "extract", str(staged_hmi), str(readback))
        execute(str(nx), "check", str(readback))
        execute(str(nx), "compile", str(work_source), str(staged_tft), "--download")
        execute(str(nx), "tft-read", str(staged_tft))

        publish_file(staged_hmi, OUTPUT / HMI_NAME)
        publish_file(staged_tft, OUTPUT / TFT_NAME)
        publish_file(work_preview, PREVIEW_OUTPUT)
        publish_file(work_switch_preview, PREVIEW_OUTPUT.parent / SWITCH_PREVIEW_NAME)
        publish_file(work_switch_all_on_preview, PREVIEW_OUTPUT.parent / SWITCH_ALL_ON_PREVIEW_NAME)
        publish_file(work_config_preview, PREVIEW_OUTPUT.parent / CONFIG_PREVIEW_NAME)
        publish_file(work_alarms_preview, PREVIEW_OUTPUT.parent / ALARMS_PREVIEW_NAME)
        publish_file(work_reboot_preview, PREVIEW_OUTPUT.parent / REBOOT_PREVIEW_NAME)
        publish_file(work_source / "pictures/picture-0003.png",
                     OUTPUT / "picture-0003.png")
        print(f"[NEXTION] Config preview: {(PREVIEW_OUTPUT.parent / CONFIG_PREVIEW_NAME).relative_to(ROOT)}")
        print(f"[NEXTION] Alarms preview: {(PREVIEW_OUTPUT.parent / ALARMS_PREVIEW_NAME).relative_to(ROOT)}")
        print(f"[NEXTION] Reboot preview: {(PREVIEW_OUTPUT.parent / REBOOT_PREVIEW_NAME).relative_to(ROOT)}")
        print(f"[NEXTION] Switch preview: {(PREVIEW_OUTPUT.parent / SWITCH_PREVIEW_NAME).relative_to(ROOT)}")
        print(f"[NEXTION] All-ON switch preview: {(PREVIEW_OUTPUT.parent / SWITCH_ALL_ON_PREVIEW_NAME).relative_to(ROOT)}")
        print(f"[NEXTION] Preview for page {PREVIEW_PAGE}: {PREVIEW_OUTPUT.relative_to(ROOT)}",
              flush=True)
        print("[NEXTION] HMI/TFT built in ignored .pio/nextion-output; "
              "tracked release files and source PNGs untouched.", flush=True)
    if refresh:
        refresh_manifest(OUTPUT / TFT_NAME)
    _record_verified_build(fingerprint)


def build_sync_800x480(nx: Path, source: Path, session: Path,
                      *, force: bool = False) -> None:
    """Reuse the established dual-model compiler and release validation."""
    import build_nextion_800x480 as dual
    python = VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    scripts = ROOT / "nextion/scripts"
    built = dual.output_dir(VERSION)
    previews = built / "previews"
    # Never promote stale simulator output from an earlier build.
    if previews.exists():
        shutil.rmtree(previews)
    previews.mkdir(parents=True)
    execute(str(python), str(scripts / "render_nextion_800x480_wifi.py"),
            "--source", str(source), "--preview", str(previews / "wifi-rssi-5-levels.png"))
    execute(str(python), str(scripts / "render_nextion_800x480_ui_assets.py"),
            "--source", str(source), "--preview", str(previews / "ui-assets"))
    execute(str(python), str(scripts / "test_nextion_800x480_no_dummy_overlap.py"))
    execute(str(python), str(ROOT / "scripts/tests/test_nextion_wifi_rssi.py"))
    execute(str(python), str(scripts / "test_nextion_800x480_wifi.py"),
            "--source", str(source))
    execute(sys.executable, str(scripts / "build_nextion_800x480.py"),
            "--source", str(source), "--nxwright", str(nx),
            "--version", VERSION, "--build", "--download",
            *(["--ignore-editor-sync"] if force else []))
    hmi = built / dual.hmi_name(VERSION)
    readback = session / "800x480-readback"
    execute(str(nx), "extract", str(hmi), str(readback))
    execute(str(nx), "check", str(readback))
    execute(str(python), str(scripts / "test_nextion_800x480_wifi.py"),
            "--source", str(readback), "--output", str(previews / "wifi-monochrome"))
    execute(str(python), str(scripts / "render_nextion_800x480_previews.py"),
            "--nxwright", str(nx), "--legacy-hmi",
            str(ROOT / "nextion/releases/6.0.0" / dual.hmi_name("6.0.0")),
            "--rebuilt-hmi", str(hmi), "--output", str(previews))
    # Read-only verification; publication happens only after both builds pass.
    import stage_nextion_800x480_release as stage
    stage.verify(source=source)


def compile_large(*, force: bool = False, ignore_editor_sync: bool = False,
                  publish_sources: bool = False, session: Path) -> None:
    """One cache for the shared HMI and both model-specific TFTs."""
    original = large_source_path()
    fingerprint = _input_fingerprint(original)
    cache = _large_cache_record()
    if not force and not _force_requested() and _cache_valid(cache, _large_output_paths(), fingerprint):
        print("[NEXTION 800x480] cache hit: verified HMI, two TFTs and previews unchanged")
        return
    cache.unlink(missing_ok=True)
    print("[NEXTION 800x480] cache miss: performing complete checked build", flush=True)
    source = original
    if not publish_sources:
        source = session / "shared-source"
        shutil.copytree(original, source)
    nx = nxwright_path()
    build_sync_800x480(nx, source, session, force=ignore_editor_sync)
    # Rendering a scratch copy does not change inputs. During sync, use the
    # fingerprint of the final generated source tree, exactly as compiled.
    if publish_sources:
        fingerprint = _input_fingerprint(original)
    _write_cache(cache, _large_output_paths(), fingerprint)


def build_all(session: Path, *, force: bool = False,
              ignore_editor_sync: bool = False, publish_sources: bool = False) -> None:
    """Common orchestration for compile, force and sync."""
    compile_nextion(refresh=False, force=force)
    compile_large(force=force, ignore_editor_sync=ignore_editor_sync,
                  publish_sources=publish_sources, session=session)


def export_local(session: Path, *, require_local: bool) -> None:
    """Export a verified current local build per family, or its tracked release."""
    import build_nextion_800x480 as dual
    small_ok = _cache_valid(CACHE_RECORD, _output_paths(), _input_fingerprint())
    large_ok = _cache_valid(_large_cache_record(), _large_output_paths(),
                            _input_fingerprint(large_source_path()))
    if require_local and not (small_ok and large_ok):
        raise RuntimeError("Nextion build inputs or outputs changed before export; rebuild required")
    if not small_ok:
        print("[NEXTION manifest] 480x320: no verified current local build; using tracked release")
    if not large_ok:
        print("[NEXTION manifest] 800x480: no verified current local build; using tracked releases")
    snapshot = snapshot_publication(session, include_releases=False)
    try:
        refresh_manifest(OUTPUT / TFT_NAME if small_ok else RELEASE / TFT_NAME,
                         dual.output_dir(VERSION) if large_ok else None)
    except BaseException:
        restore_publication(snapshot)
        raise


def snapshot_publication(session: Path, *,
                         include_releases: bool = True) -> dict[Path, Path | None]:
    """Back up release/manifest destinations before any publication."""
    folder = session / "publication-backup"
    folder.mkdir()
    binary = ROOT / "binary"
    # Include every destination, including currently missing large-panel files.
    import stage_nextion_800x480_release as stage
    paths = set(RELEASE.glob("*"))
    paths.update(RELEASE / name for name in stage.FILES)
    large_prefix = stage.BASE_NAME + "-"
    for page in ("Splash", "globals", "pageAlarms", "pageCfgMenu", "pageHelp",
                 "pageHome", "pageKeyBoard", "pageKeyPad", "pageReboot"):
        paths.add(RELEASE / stage.BASE_NAME / "previews" / (large_prefix + page + ".png"))
    for suffix in ("wifi-rssi-5-levels.png",
                   "colored-temperature-icons-source-composite.png",
                   "config-full-width-browse-rows-source-composite.png",
                   "alarms-full-width-browse-rows-source-composite.png",
                   "footer-native-all-borders-complete.png"):
        paths.add(RELEASE / stage.BASE_NAME / "previews" / (large_prefix + suffix))
    paths.add(SOURCE.parent / "previews" / PREVIEW_NAME)
    paths.update(binary.glob("*.tft"))
    paths.add(binary / "manifest.json")
    # Include expected output names even if missing, so rollback removes them.
    paths.update((SOURCE.parent / "previews" if p.suffix == ".png" else RELEASE) / p.name for p in _output_paths()
                 if p.name != "picture-0003.png")
    for model in (MODEL, "NX8048P050_011", "NX8048P070_011"):
        paths.add(binary / f"FlowIO_Nextion_{model}-{VERSION}.tft")
    if not include_releases:
        paths = {path for path in paths if path.parent == binary}
    snapshot = {}
    for i, path in enumerate(sorted(paths)):
        if path.is_file():
            backup = folder / str(i)
            shutil.copy2(path, backup)
            snapshot[path] = backup
        elif not path.exists():
            snapshot[path] = None
    return snapshot


def restore_publication(snapshot: dict[Path, Path | None]) -> None:
    for path, backup in snapshot.items():
        if backup is None:
            path.unlink(missing_ok=True)
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(backup, path)



def _flatten_toml(value, prefix=()):
    """Expose typed TOML leaves for conservative, field-level comparison."""
    if isinstance(value, dict):
        return {key: item for name, child in value.items()
                for key, item in _flatten_toml(child, prefix + (name,)).items()}
    if isinstance(value, list):
        return {key: item for i, child in enumerate(value)
                for key, item in _flatten_toml(child, prefix + (i,)).items()}
    return {prefix: value}


def _toml_source_covers_editor(baseline: Path, source: Path, editor: Path,
                               *, ignored_keys=()) -> bool:
    """True only when every Editor change is already in source.

    Changes made exclusively in source are retained. The app display name is
    non-executable metadata and may be explicitly ignored by the caller.
    Actual concurrent or Editor-only changes must still block the import.
    """
    import tomllib
    before, local, incoming = (
        _flatten_toml(tomllib.loads(p.read_text(encoding="utf-8")))
        for p in (baseline, source, editor))
    missing = object()
    return all(key in ignored_keys or
               incoming.get(key, missing) == before.get(key, missing) or
               incoming.get(key, missing) == local.get(key, missing)
               for key in before.keys() | local.keys() | incoming.keys())


def _nx_picture_refs_equal(local: Path, editor: Path, pictures: list[str]) -> bool:
    """Normalize nxwright's symbolic picture syntax using verified app order."""
    if not isinstance(pictures, list) or len(set(pictures)) != len(pictures):
        raise RuntimeError("Invalid/ambiguous Nextion picture mapping")

    def canonical(path):
        content = path.read_text(encoding="utf-8")

        def replace(match):
            name = match.group(1)
            if name not in pictures:
                raise RuntimeError(f"Unknown Nextion picture reference: {name}")
            return str(pictures.index(name))

        return re.sub(r"@pic\((picture-\d{4})\)", replace, content)

    return canonical(local) == canonical(editor)


def _render_sync_generated_pictures(source: Path, work: Path, python: Path) -> Path:
    """Render into a disposable copy; never change tracked source pictures."""
    staged = work / "renderer-verification"
    shutil.copytree(source, staged)
    previews = work / "renderer-previews"
    previews.mkdir()
    scripts = ROOT / "nextion" / "scripts"
    for script, extra in (
        ("render_nx_home.py", ("--preview", str(previews / "home.png"))),
        ("render_nx_switches.py", ("--preview", str(previews / "switches.png"),
                                  "--preview-on", str(previews / "switches-on.png"))),
        ("render_nx_config.py", ("--preview", str(previews / "config.png"))),
        ("render_nx_alarms.py", ("--preview", str(previews / "alarms.png"))),
        ("render_nx_reboot.py", ("--preview", str(previews / "reboot.png"))),
    ):
        execute(str(python), str(scripts / script), "--source", str(staged), *extra)
    return staged


def _generated_picture_matches(generated: Path, editor: Path, diff_path: Path,
                               python: Path):
    """Compare pixels in nxwright's Python, not PlatformIO's host interpreter.

    The host Python may be 3.13, 3.14 or another compatible version without
    Pillow. The pinned nxwright virtualenv already contains Pillow because
    all the graphical renderers use that interpreter.
    """
    command = [str(python), str(ROOT / "nextion/scripts/check_nextion_image.py"),
               str(generated), str(editor), str(diff_path)]
    result = subprocess.run(command, cwd=ROOT, check=True, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    parsed = json.loads(result.stdout)
    return bool(parsed["validated"]), str(parsed["detail"])


def sync_editor() -> None:
    """Import Editor deltas with a three-way merge; fail closed on conflicts."""
    import check_editor_sync as guard
    import tomllib
    nx = nxwright_path()
    folder = ROOT / ".pio" / "nextion-sync"
    folder.mkdir(parents=True, exist_ok=True)
    session = Path(tempfile.mkdtemp(prefix="import-", dir=folder))
    print(f"[NEXTION sync] Backups and review files: {session}", flush=True)

    def inventory(root):
        return {p.relative_to(root).as_posix(): _sha(p)
                for p in root.rglob("*") if p.is_file()}

    # Compare decoded content, not serialization details. Pillow is already
    # installed in the pinned nxwright environment used by the renderers.
    python = VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    semantic_cache = {}
    execute(str(python), str(ROOT / "nextion/scripts/test_nextion_sync_merge.py"))

    def semantic(path):
        if not path.is_file():
            return None
        key = (path, _sha(path))
        if key in semantic_cache:
            return semantic_cache[key]
        if path.suffix == ".toml":
            value = ("toml", tomllib.loads(path.read_text(encoding="utf-8")))
        elif path.suffix == ".nx":
            value = ("nx", path.read_text(encoding="utf-8"))
        elif path.suffix == ".png":
            # Use the same interpreter on Windows, Linux and macOS.
            script = (
                "from PIL import Image; import hashlib,sys; "
                "im=Image.open(sys.argv[1]).convert('RGBA'); "
                "print(im.size, hashlib.sha256(im.tobytes()).hexdigest())"
            )
            value = ("png", subprocess.check_output(
                [str(python), "-c", script, str(path)], text=True).strip())
        else:
            value = ("bytes", key[1])
        semantic_cache[key] = value
        return value

    def equivalent(left, right):
        if left.is_file() != right.is_file():
            return False
        return (not left.is_file() or _sha(left) == _sha(right)
                or semantic(left) == semantic(right))

    plans = []
    conflicts = []
    for model in guard.MODELS:
        source = ROOT / "nextion" / "releases" / VERSION / f"FlowIO_Nextion_{model}-{VERSION}" / "source"
        hmi = RELEASE / f"FlowIO_Nextion_{model}-{VERSION}.HMI"
        receipt = source.parent / "editor-sync.json"
        work = session / model
        work.mkdir()
        backup = work / hmi.name
        shutil.copy2(hmi, backup)
        original = work / "original-source"
        shutil.copytree(source, original)
        if receipt.exists():
            shutil.copy2(receipt, work / "original-receipt.json")
        source_rev = guard.latest(ROOT, source.relative_to(ROOT).as_posix())
        receipt_rev = guard.latest(ROOT, receipt.relative_to(ROOT).as_posix())
        base_rev = receipt_rev or source_rev
        # A committed receipt identifies the last imported HMI even if
        # independent source edits were committed afterwards. A developer
        # may also edit the HMI twice before making a Git commit: use the
        # ignored, checksum-verified last-good HMI in that case.
        baseline_hmi = work / "baseline.HMI"
        current_record = json.loads(receipt.read_text(encoding="utf-8")) if receipt.is_file() else {}
        expected = current_record.get("hmi_sha256")
        local_good = ROOT / ".pio" / "nextion-sync" / "last-good" / hmi.name
        if (current_record.get("import_format") == 2 and local_good.is_file()
                and _sha(local_good) == expected):
            shutil.copy2(local_good, baseline_hmi)
            baseline_label = "local-last-good"
        else:
            if not base_rev:
                raise RuntimeError(f"No source baseline for {model}")
            with baseline_hmi.open("wb") as stream:
                subprocess.run(["git", "show", f"{base_rev}:{hmi.relative_to(ROOT).as_posix()}"],
                               cwd=ROOT, stdout=stream, check=True)
            if receipt_rev:
                previous = json.loads(guard.git(ROOT, "show",
                    f"{receipt_rev}:{receipt.relative_to(ROOT).as_posix()}"))
                if previous.get("hmi_sha256") != _sha(baseline_hmi):
                    raise RuntimeError(f"Committed receipt does not match baseline HMI: {model}")
            if (current_record.get("import_format") == 2
                    and expected != _sha(baseline_hmi)):
                raise RuntimeError(
                    f"{model}: validated previous HMI cannot be recovered; "
                    "do not infer a baseline from an unrelated Git revision")
            baseline_label = base_rev[:12]
        print(f"[NEXTION sync] {model}: baseline={baseline_label}, "
              f"HMI {'unchanged' if _sha(baseline_hmi) == _sha(backup) else 'changed'}",
              flush=True)
        baseline = work / "baseline"
        extracted = work / "extracted"
        for binary, destination in ((baseline_hmi, baseline), (backup, extracted)):
            execute(str(nx), "extract", str(binary), str(destination))
            execute(str(nx), "check", str(destination))
        old_app = tomllib.loads((original / "app.toml").read_text(encoding="utf-8"))
        new_app = tomllib.loads((extracted / "app.toml").read_text(encoding="utf-8"))
        if any(old_app.get(k) != new_app.get(k) for k in ("screen", "rotation", "encoding")):
            conflicts.append(f"{model}: screen/rotation/encoding changed")
        if old_app.get("pictures") != new_app.get("pictures"):
            conflicts.append(f"{model}: picture mapping changed; manual review required")
        before, after, local = map(inventory, (baseline, extracted, original))
        working_copy = work / "working_copy"
        shutil.copytree(original, working_copy)
        generated = ({"pictures/picture-0003.png"} | {
            f"pictures/picture-{i:04d}.png" for i in range(24, 64)}
            if model == MODEL else {f"pictures/picture-{i:04d}.png" for i in range(14, 36)})
        rendered = None
        for name in sorted(before.keys() | after.keys()):
            old, new, current = before.get(name), after.get(name), local.get(name)
            if old == new or equivalent(baseline / name, extracted / name):
                continue
            if current == new or equivalent(original / name, extracted / name):
                print(f"[NEXTION sync] {model}: already reconciled {name}", flush=True)
                continue
            if (name.endswith(".nx") and (original / name).is_file()
                    and (extracted / name).is_file()
                    and _nx_picture_refs_equal(original / name, extracted / name,
                                               new_app.get("pictures", []))):
                print(f"[NEXTION sync] {model}: symbolic picture references reconciled in {name}")
                continue
            if (name.endswith(".toml") and (original / name).is_file()
                    and (extracted / name).is_file()
                    and _toml_source_covers_editor(
                        baseline / name, original / name, extracted / name,
                        ignored_keys={("name",)} if name == "app.toml" else ())):
                print(f"[NEXTION sync] {model}: preserving source-only TOML changes in {name}")
                continue
            if name in generated:
                if model == MODEL and rendered is None:
                    rendered = _render_sync_generated_pictures(original, work, python)
                validated, detail = _generated_picture_matches(
                    (rendered / name) if rendered is not None else original / name,
                    extracted / name, work / "renderer-diffs" / name, python)
                if validated:
                    print(f"[NEXTION sync] {model}: validated generated {name}: {detail}", flush=True)
                else:
                    conflicts.append(f"{model}: generated picture {name}: {detail}")
                continue
            target = working_copy / name
            if current != old and not equivalent(original / name, baseline / name):
                # Merge non-overlapping edits to Nextion event code only.
                # Never auto-resolve conflicting lines, binary resources or TOML.
                if name.endswith(".nx") and all(v is not None for v in (old, new, current)):
                    merged = subprocess.run(
                        ["git", "merge-file", "-p", str(original / name),
                         str(baseline / name), str(extracted / name)],
                        cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                    if merged.returncode == 0:
                        target.write_bytes(merged.stdout)
                        print(f"[NEXTION sync] {model}: merged {name}", flush=True)
                        continue
                    if merged.returncode > 0 and b"<<<<<<<" in merged.stdout:
                        review = work / "conflicts" / name
                        review.parent.mkdir(parents=True, exist_ok=True)
                        review.write_bytes(merged.stdout)
                conflicts.append(f"{model}: concurrent source/HMI change in {name} "
                                 f"(baseline={old}, editor={new}, source={current})")
                continue
            if new is None:
                target.unlink()
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(extracted / name, target)
            print(f"[NEXTION sync] {model}: import {name}", flush=True)
        if not conflicts:
            # The canonical 3.5-inch sources intentionally omit generated
            # pictures 24..63: the real build renders them into its scratch
            # copy. Checking the raw working copy would incorrectly report
            # missing assets even for an already reconciled HMI.
            checked = working_copy
            if model == MODEL:
                validation = work / "working-copy-validation"
                validation.mkdir()
                checked = _render_sync_generated_pictures(working_copy, validation, python)
            execute(str(nx), "check", str(checked))
        plans.append((source, hmi, receipt, work, working_copy, local, _sha(backup)))
    if conflicts:
        raise RuntimeError("Import blocked; originals untouched. Review " + str(session)
                           + "\n" + "\n".join(conflicts))
    for source, hmi, receipt, work, working_copy, local, digest in plans:
        if inventory(source) != local or _sha(hmi) != digest:
            raise RuntimeError(f"Concurrent edit during import: {source}")
    if os.getenv("FLOW_NEXTION_SYNC_PREVIEW") == "1":
        print("[NEXTION sync] Preview only; sources and receipts untouched.")
        return
    publication = snapshot_publication(session)
    publishing = False
    applied = []
    try:
        for source, hmi, receipt, work, working_copy, local, digest in plans:
            applied.append((source, receipt, work))
            desired = inventory(working_copy)
            for name in sorted(local.keys() | desired.keys()):
                if local.get(name) == desired.get(name):
                    continue
                target = source / name
                if name not in desired:
                    target.unlink()
                else:
                    target.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(working_copy / name, target)
            record = {"hmi_sha256": digest, "nxwright_commit": NXWRIGHT_COMMIT,
                      "import_format": 1}
            receipt.write_text(json.dumps(record, sort_keys=True) + "\n", encoding="utf-8")
        # Rebuild all three TFTs from the reconciled sources, without exporting
        # any manifest before both pipelines have completed their checks.
        build_all(session, force=True, publish_sources=True)
        for source, hmi, receipt, work, working_copy, local, digest in plans:
            if _sha(hmi) != digest:
                raise RuntimeError(f"Editor HMI changed during build: {hmi}")
        publishing = True
        for path in _output_paths():
            if path.name != "picture-0003.png":
                publish_file(path, (SOURCE.parent / "previews" if path.suffix == ".png" else RELEASE) / path.name)
        publish_file(OUTPUT / "picture-0003.png", SOURCE / "pictures/picture-0003.png")
        publish_file(PREVIEW_OUTPUT, SOURCE.parent / "previews" / PREVIEW_NAME)
        import stage_nextion_800x480_release as stage
        stage.main()
        # Receipts must describe the final rebuilt HMI, not the Editor input.
        for source, hmi, receipt, work, working_copy, local, digest in plans:
            record = {"hmi_sha256": _sha(hmi), "nxwright_commit": NXWRIGHT_COMMIT,
                      "import_format": 1}
            receipt.write_text(json.dumps(record, sort_keys=True) + "\n", encoding="utf-8")
        refresh_manifest(RELEASE / TFT_NAME)
        # Keep the fingerprint captured by the actual build. If the promoted
        # source atlas changes it, the next compile must miss the cache.
    except BaseException:
        if publishing:
            restore_publication(publication)
        CACHE_RECORD.unlink(missing_ok=True)
        _large_cache_record().unlink(missing_ok=True)
        for source, receipt, work in reversed(applied):
            shutil.rmtree(source)
            shutil.copytree(work / "original-source", source)
            old_receipt = work / "original-receipt.json"
            if old_receipt.exists():
                shutil.copy2(old_receipt, receipt)
            else:
                receipt.unlink(missing_ok=True)
        raise
    print("[NEXTION sync] Imported, rebuilt and published locally. Review git diff and commit releases, sources and receipts.")
    print(f"[NEXTION sync] Backups retained: {session}")



def _auto_record_verified_pair() -> None:
    """Write the two paired fingerprints and keep a local last-good HMI copy.

    All writes occur only after a fully validated build or Editor import.
    The committed receipt is portable; the ignored copy permits another local
    sync before a developer commits the updated HMI and receipt together.
    """
    import auto_nextion_sync as tracking
    last_good = ROOT / ".pio" / "nextion-sync" / "last-good"
    last_good.mkdir(parents=True, exist_ok=True)
    for model in tracking.MODELS:
        tracking.write(ROOT, model)
        hmi = tracking.hmi_path(ROOT, model)
        target = last_good / hmi.name
        temporary = target.with_name(target.name + ".nextion-tmp")
        shutil.copy2(hmi, temporary)
        os.replace(temporary, target)
        print(f"[NEXTION auto] {model}: validated pair recorded", flush=True)



def _binary_manifest_current() -> bool:
    """Check the OTA catalogue against the canonical TFTs."""
    from nextion_tft_selection import release_sources
    binary = ROOT / "binary"
    manifest = binary / "manifest.json"
    try:
        active = release_sources(ROOT, VERSION)
        payload = json.loads(manifest.read_text(encoding="utf-8"))
        entries = [item for item in payload["artifacts"]["nextion"]
                   if item.get("version") == VERSION]
        models = ("NX4832K035_011", "NX8048P050_011", "NX8048P070_011")
        if len(entries) != len(models):
            return False
        for model in models:
            matched = [item for item in entries
                       if item.get("display_compatibility") == model]
            if len(matched) != 1:
                return False
            item = matched[0]
            filename = f"FlowIO_Nextion_{model}-{VERSION}.tft"
            path = binary / filename
            if (item.get("path") != filename or not path.is_file()
                    or path.stat().st_size < 4096
                    or item.get("size") != path.stat().st_size
                    or item.get("sha256") != _sha(path)):
                return False
            if model in active and _sha(path) != _sha(active[model]):
                return False
        return True
    except (OSError, ValueError, KeyError, TypeError, AttributeError):
        return False


def auto_nextion() -> None:
    """One safe default command for bidirectional HMI/source synchronization.

    A first migration is delegated to the conservative historical importer.
    Newer receipts identify the direction by SHA-256, not commit timestamps.
    Real concurrent or generated-asset conflicts remain blocking.
    """
    import auto_nextion_sync as tracking
    import build_nextion_800x480 as dual
    decisions = {model: tracking.classify(ROOT, model)
                 for model in tracking.MODELS}
    for model, decision in decisions.items():
        print(f"[NEXTION auto] {model}: {decision}", flush=True)

    # Legacy repositories require one successful reviewed import before the
    # pair can be trusted. Never forge a baseline from incompatible HMI/PNG.
    if any(mode in ("bootstrap", "hmi", "both") for mode in decisions.values()):
        if "bootstrap" in decisions.values():
            # A shallow checkout makes git log incorrectly report HEAD as the
            # revision of every source/HMI file. Never infer a baseline from it.
            import check_editor_sync as guard
            if guard.git(ROOT, "rev-parse", "--is-shallow-repository") == "true":
                raise RuntimeError(
                    "Nextion first synchronization requires full Git history. "
                    "Use a normal git clone or fetch the missing history "
                    "(git fetch --unshallow) before running again.")
        print("[NEXTION auto] Importing Editor changes; conflicts stay protected.",
              flush=True)
        sync_editor()
        _auto_record_verified_pair()
        return

    (ROOT / ".pio").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="nextion-auto-", dir=ROOT / ".pio") as folder:
        session = Path(folder)
        initial = {model: (tracking.sha(tracking.hmi_path(ROOT, model)),
                           tracking.fingerprint(ROOT, model))
                   for model in tracking.MODELS}
        # Only the auto-sync guard can bypass the older commit-order guard.
        # nxwright check/build/compile/tft-read and graphical checks remain.
        build_all(session, ignore_editor_sync=True)
        for model in tracking.MODELS:
            if (tracking.sha(tracking.hmi_path(ROOT, model)),
                    tracking.fingerprint(ROOT, model)) != initial[model]:
                raise RuntimeError(f"Nextion {model} was edited during build; "
                                   "nothing will be published")
        # A true cache hit must not rewrite binary/manifest.json timestamps,
        # re-export TFTs or dirty tracked HMI files merely because PIO ran.
        if all(mode == "clean" for mode in decisions.values()) and _binary_manifest_current():
            print("[NEXTION auto] Up to date: verified build cache and OTA manifest; no changes.", flush=True)
            return
        snapshot = snapshot_publication(session)
        saved_receipts = {}
        for model in tracking.MODELS:
            receipt = tracking.receipt_path(ROOT, model)
            saved_receipts[receipt] = receipt.read_bytes() if receipt.is_file() else None
        try:
            export_folder = session / "export"
            export_folder.mkdir()
            export_local(export_folder, require_local=True)
            for model, mode in decisions.items():
                if mode != "source":
                    continue
                built = (OUTPUT / HMI_NAME if model == MODEL else
                         dual.output_dir(VERSION) / dual.hmi_name(VERSION))
                destination = tracking.hmi_path(ROOT, model)
                if tracking.sha(built) != tracking.sha(destination):
                    publish_file(built, destination)
                    print(f"[NEXTION auto] {model}: rebuilt HMI from nxwright",
                          flush=True)
            # Do not dirty receipt files on cache hits or no-op runs.
            if any(mode == "source" for mode in decisions.values()):
                _auto_record_verified_pair()
        except BaseException:
            restore_publication(snapshot)
            for path, data in saved_receipts.items():
                if data is None:
                    path.unlink(missing_ok=True)
                else:
                    path.write_bytes(data)
            raise
    print("[NEXTION auto] All three TFTs validated; no Git push performed.")


def compile_all(*, force: bool = False) -> None:
    """Build both families without changing tracked sources or releases."""
    (ROOT / ".pio").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="nextion-build-all-", dir=ROOT / ".pio") as folder:
        session = Path(folder)
        build_all(session, force=force, ignore_editor_sync=force)
        export_local(session, require_local=True)
    print("[NEXTION] All three TFTs and both HMIs verified; tracked files untouched.")


def force_nextion() -> None:
    compile_all(force=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("compile", "manifest", "sync", "force"))
    args = parser.parse_args()
    # Official Editor HMI is the sole source of truth. No renderer may
    # overwrite an extracted native picture during normal compilation.
    if args.mode in ("sync", "compile", "force"):
        import hmi_reference
        hmi_reference.compile_from_hmi(force=args.mode == "force")
        return
    # Manifest-only exports existing TFTs; source synchronization is irrelevant.
    # The export helper retains its own TFT and manifest integrity checks.
    # Also clean old preview copies in manifest-only mode: no legacy PNG
    # should remain in binary/ after either PlatformIO Nextion target.
    cleanup_legacy_previews()
    (ROOT / ".pio").mkdir(exist_ok=True)
    # Manifest-only refreshes the real HTTP catalogue from checked-in TFTs.
    # It cannot dirty Git because binary/manifest.json is untracked.
    execute(sys.executable,
            str(ROOT / "nextion/scripts/refresh_nextion_manifest.py"),
            "--local-only")


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        # Keep normal PlatformIO output readable instead of displaying two
        # nested Python/SCons tracebacks. NEXTION_DEBUG=1 keeps tracebacks.
        print(f"\n[NEXTION ÉCHEC] {error}", file=sys.stderr, flush=True)
        if os.environ.get("NEXTION_DEBUG") == "1":
            raise
        sys.exit(1)
