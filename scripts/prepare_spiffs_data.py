from pathlib import Path
import gzip
import shutil
import os
import re
import subprocess
import json
import sys
import hashlib

scripts_dir = str(Path.cwd() / "scripts")
if scripts_dir not in sys.path:
    sys.path.insert(0, scripts_dir)

from version_utils import normalize_config_string
from web_minify import minify_js

Import("env")


def _gzip_file(src: Path, dst: Path):
    dst.parent.mkdir(parents=True, exist_ok=True)
    source = src.read_bytes()
    if src.suffix == ".js":
        # The filesystem copy drops indentation and comment lines (see web_minify).
        source = minify_js(source.decode("utf-8")).encode("utf-8")
    payload = gzip.compress(source, mtime=0)
    _write_bytes_if_changed(dst, payload)


def _write_bytes_if_changed(path: Path, payload: bytes):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.is_file() or path.read_bytes() != payload:
        path.write_bytes(payload)


def _copy_if_changed(source: Path, destination: Path):
    # Preserve the output timestamp when the source bytes are unchanged.
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.is_file() and destination.read_bytes() == source.read_bytes():
        return
    shutil.copy2(source, destination)


def _staged_digest(directory: Path):
    digest = hashlib.sha256()
    for path in sorted(p for p in directory.rglob("*") if p.is_file()):
        rel = path.relative_to(directory).as_posix().encode("utf-8")
        digest.update(len(rel).to_bytes(4, "big"))
        digest.update(rel)
        payload = path.read_bytes()
        digest.update(len(payload).to_bytes(8, "big"))
        digest.update(hashlib.sha256(payload).digest())
    return digest.hexdigest()


project_dir = Path(env.subst("$PROJECT_DIR"))
build_dir = Path(env.subst("$BUILD_DIR"))
src_dir = project_dir / "data"
staging_dir = build_dir / "spiffs_data"
pio_env = str(env.subst("$PIOENV") or "").strip()
cfgdocs_profile = ""
try:
    cfgdocs_profile = str(env.GetProjectOption("custom_cfgdocs_profile") or "").strip().lower()
except Exception:
    cfgdocs_profile = ""


def _cpp_define_enabled(name):
    for define in env.get("CPPDEFINES", []):
        if isinstance(define, (tuple, list)) and define:
            if str(define[0]) != name:
                continue
            value = define[1] if len(define) > 1 else 1
            return str(value).strip().lower() not in ("", "0", "false", "off")
        token = str(define).strip()
        if token == name:
            return True
        if token.startswith(name + "="):
            return token.split("=", 1)[1].strip().lower() not in ("", "0", "false", "off")

    try:
        raw_flags = env.GetProjectOption("build_flags")
    except Exception:
        raw_flags = ""
    if isinstance(raw_flags, (tuple, list)):
        raw_flags = " ".join(str(flag) for flag in raw_flags)
    match = re.search(r"(?:^|\s)-D\s*" + re.escape(name) + r"(?:=([^\s]+))?", str(raw_flags))
    if match:
        value = match.group(1) if match.group(1) is not None else "1"
        return value.strip().lower() not in ("", "0", "false", "off")
    return False


cfgdocs_tft_enabled = True


def _run_step(cmd):
    print(f"[prepare_spiffs_data] run: {' '.join(cmd)}")
    step_env = os.environ.copy()
    if pio_env:
        step_env["PIOENV"] = pio_env
    if cfgdocs_profile:
        step_env["FLOW_CFGDOC_PROFILE"] = cfgdocs_profile
    step_env["FLOW_CFGDOC_TFT_ENABLED"] = "1" if cfgdocs_tft_enabled else "0"
    subprocess.run(cmd, cwd=str(project_dir), check=True, env=step_env)

if src_dir.exists():
    transients = (
        project_dir / "data" / "webinterface" / "cfgdocs.json",
        project_dir / "data" / "webinterface" / "cfgmods.json",
        project_dir / "data" / "webinterface" / "cfgdocs.jz",
        project_dir / "data" / "webinterface" / "cfgmods.jz",
    )
    # Ensure a clean state before regeneration.
    for transient in transients:
        if transient.exists():
            transient.unlink()
    _run_step(["python3", "scripts/generate_config_docs.py"])
    # The Nextion uses *the same resolved Web hierarchy*, not a copied
    # list. Profile-specific aliases and virtual branches are generated
    # before the ESP32 sources are compiled.
    _run_step(["python3", "scripts/generate_hmi_config_paths.py"])
    _run_step(["python3", "scripts/generate_cfgdoc_chunks.py"])
    # Keep only segmented cfgdoc assets in source data.
    for transient in transients:
        if transient.exists():
            transient.unlink()
            print(f"[prepare_spiffs_data] removed transient {transient}")

    staging_dir.mkdir(parents=True, exist_ok=True)
    desired = set()

    compressed_sources = {
        Path("webinterface/index.html"): Path("webinterface/index.html.gz"),
        Path("webinterface/sh.html"): Path("webinterface/sh.html.gz"),
        Path("webinterface/app.js"): Path("webinterface/app.js.gz"),
        Path("webinterface/i18n/fr.json"): Path("webinterface/i18n/fr.json.gz"),
        Path("webinterface/i18n/en.json"): Path("webinterface/i18n/en.json.gz"),
        Path("webinterface/app-core.css"): Path("webinterface/app-core.css.gz"),
        Path("webinterface/app-core.js"): Path("webinterface/app-core.js.gz"),
        Path("webinterface/light.html"): Path("webinterface/light.html.gz"),
        Path("webinterface/light.css"): Path("webinterface/light.css.gz"),
        Path("webinterface/light.js"): Path("webinterface/light.js.gz"),
        Path("webinterface/prov.html"): Path("webinterface/prov.html.gz"),
        Path("webinterface/prov.js"): Path("webinterface/prov.js.gz"),
        Path("webinterface/modbus.js"): Path("webinterface/modbus.js.gz"),
        Path("webinterface/runtimeui.json"): Path("webinterface/runtimeui.json.gz"),
    }
    cfgdoc_dir = src_dir / "wc"
    if cfgdoc_dir.exists():
        for cfgdoc_src in sorted(cfgdoc_dir.glob("*.j")):
            rel = cfgdoc_src.relative_to(src_dir)
            compressed_sources[rel] = rel.with_suffix(".j.gz")
    generated_outputs = set(compressed_sources.values())

    for path in src_dir.rglob("*"):
        if not path.is_file():
            continue
        rel = path.relative_to(src_dir)
        if rel.parts[:2] == ("webinterface", "cfgdoc"):
            continue
        if rel in compressed_sources or rel in generated_outputs:
            continue
        dst = staging_dir / rel
        _copy_if_changed(path, dst)
        desired.add(rel)

    for src_rel, dst_rel in compressed_sources.items():
        src = src_dir / src_rel
        if src.exists():
            _gzip_file(src, staging_dir / dst_rel)
            desired.add(dst_rel)

    # Fingerprint of the versioned web assets: the firmware reads it instead of
    # hashing every asset itself the first time a page asks for its version.
    web_fingerprint = hashlib.sha256()
    for rel in sorted(r for r in desired if r.parts[0] in ("webinterface", "wc")):
        web_fingerprint.update(rel.as_posix().encode("utf-8") + b"\0")
        web_fingerprint.update(hashlib.sha256((staging_dir / rel).read_bytes()).digest())
    version_rel = Path("webinterface/version.txt")
    _write_bytes_if_changed(staging_dir / version_rel, web_fingerprint.hexdigest()[:8].encode("ascii"))
    desired.add(version_rel)

    try:
        release_version = str(env.GetProjectOption("custom_version") or "0.0.0")
    except Exception:
        release_version = "0.0.0"
    release_version = normalize_config_string(release_version)
    release_descriptor = {
        "format": 1,
        "product": "Flow.IO",
        "version": release_version,
        "hardware": "WaveshareESP32S3",
    }
    _write_bytes_if_changed(
        staging_dir / "release.json",
        (json.dumps(release_descriptor, separators=(",", ":")) + "\n").encode("utf-8"),
    )
    desired.add(Path("release.json"))

    # A/B OTA migration marker: only images produced by the new paired
    # release exporter contain this file. A legacy filesystem (without the
    # marker) is eligible for an explicit two-click migration, never auto-OTA.
    _write_bytes_if_changed(staging_dir / "ota-paired-v1.marker", b"flowio-paired-ota-v1\n")
    desired.add(Path("ota-paired-v1.marker"))

    # Remove obsolete generated assets; deletions must also invalidate SPIFFS.
    for old in sorted(staging_dir.rglob("*"), reverse=True):
        if old.is_file() and old.relative_to(staging_dir) not in desired:
            old.unlink()
        elif old.is_dir() and not any(old.iterdir()):
            old.rmdir()

    # This signature represents the exact resulting filesystem image input.
    # The exporter uses it as a SCons dependency to detect edits and removals.
    env["FLOW_SPIFFS_CONTENT_SHA256"] = _staged_digest(staging_dir)

    env.Replace(PROJECT_DATA_DIR=str(staging_dir), PROJECTDATA_DIR=str(staging_dir))
    print(f"[prepare_spiffs_data] staging {src_dir} -> {staging_dir}")
