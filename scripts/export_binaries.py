from datetime import datetime
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import zipfile

scripts_dir = str(Path.cwd() / "scripts")
if scripts_dir not in sys.path:
    sys.path.insert(0, scripts_dir)

from version_utils import normalize_config_string

Import("env")


_ARTIFACT_RE = re.compile(
    r"^(?P<software>[A-Za-z0-9][A-Za-z0-9._-]*)-(?P<version>[0-9][0-9A-Za-z._-]*)\.(?P<ext>bin|tft)$"
)
_VERSION_SANITIZE_RE = re.compile(r"[^0-9A-Za-z._-]+")
_WAVESHARE_ENV = "Flowio-waveshare-esp32-s3"
_NEXTION_FILENAME_RE = re.compile(
    r"^FlowIO_Nextion_(?P<model>NX[0-9]{4}[A-Za-z][0-9]{3}(?:[_-][0-9]{3}(?:[RCN])?(?:[_-][A-Za-z0-9]+)*)?)-"
    r"(?P<version>[0-9]+\.[0-9]+\.[0-9]+)\.tft$"
)
_NEXTION_MODEL_RE = re.compile(
    r"^(?P<base>NX[0-9]{4}[A-Za-z][0-9]{3})"
    r"(?:[_-](?P<revision>[0-9]{3})(?P<touch>[RCN])?(?P<suffix>(?:[_-][A-Za-z0-9]+)*))?$",
    re.IGNORECASE,
)


def _project_dir():
    return Path(env.subst("$PROJECT_DIR"))


def _binary_dir():
    out_dir = _project_dir() / "binary"
    if env.get("FLOW_MEMORY_DIAGNOSTICS", False):
        out_dir /= "diagnostics"
    out_dir.mkdir(parents=True, exist_ok=True)
    return out_dir


def _clean_value(value):
    return normalize_config_string(value)


def _sanitize_version(value):
    cleaned = _VERSION_SANITIZE_RE.sub("", _clean_value(value))
    return cleaned if cleaned else "0.0.0"


def _resolve_firmware_version():
    version = ""
    try:
        version = _sanitize_version(env.GetProjectOption("custom_version"))
    except Exception:
        version = ""

    if version:
        return version

    for define in env.get("CPPDEFINES", []):
        if isinstance(define, (tuple, list)) and len(define) >= 2 and define[0] == "FIRMW":
            version = _sanitize_version(define[1])
            if version:
                return version

    return "0.0.0"


def _resolve_define_version(name):
    for define in env.get("CPPDEFINES", []):
        if isinstance(define, (tuple, list)) and len(define) >= 2 and define[0] == name:
            return _sanitize_version(define[1])
    return "0.0.0"


def _normalize_nextion_compatibility(model):
    match = _NEXTION_MODEL_RE.fullmatch(str(model or "").strip())
    if not match:
        raise ValueError(f"modèle Nextion invalide: {model}")
    touch = (match.group("touch") or "").upper()
    if touch in ("R", "C"):
        raise ValueError("le nom d'un artefact Nextion doit omettre le marqueur tactile R/C")

    compatibility = match.group("base").upper()
    revision = match.group("revision")
    if revision:
        compatibility += "_" + revision
        if touch == "N":
            compatibility += "N"
        suffix = match.group("suffix") or ""
        if suffix:
            compatibility += re.sub(r"[_-]", "_", suffix.upper())
    return compatibility


def _parse_nextion_filename(filename):
    match = _NEXTION_FILENAME_RE.fullmatch(str(filename or ""))
    if not match:
        raise ValueError(
            "format attendu: FlowIO_Nextion_<MODELE_COMPATIBLE>-<VERSION>.tft"
        )
    return {
        "display_compatibility": _normalize_nextion_compatibility(match.group("model")),
        "version": match.group("version"),
    }


def _sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _partition_table_path():
    try:
        option = env.GetProjectOption("board_build.partitions")
    except Exception:
        return None
    if not option:
        return None
    path = Path(option)
    return path if path.is_absolute() else _project_dir() / path


def _expected_filesystem_size():
    """Size of the SPIFFS release slot, read from the project partition table."""
    path = _partition_table_path()
    if path is None or not path.is_file():
        raise RuntimeError(
            "partition table not found; set board_build.partitions in platformio.ini"
        )
    for row in csv.reader(path.read_text(encoding="utf-8").splitlines()):
        if not row or row[0].lstrip().startswith("#"):
            continue
        _, kind, subtype, _, size = [field.strip() for field in row[:5]]
        if kind == "data" and subtype == "spiffs":
            return int(size, 0)
    raise RuntimeError(f"no SPIFFS release slot defined in {path}")


def _write_release_package(version):
    """Create the browser-upload package once both images for a version exist."""
    out_dir = _binary_dir()
    firmware = out_dir / f"flowios3-{version}.bin"
    filesystem = out_dir / f"flowios3-spiffs-{version}.bin"
    if not firmware.is_file() or not filesystem.is_file():
        return
    expected_filesystem_size = _expected_filesystem_size()
    if filesystem.stat().st_size != expected_filesystem_size:
        package = out_dir / f"flowio-{version}.zip"
        if package.exists():
            package.unlink()
        raise RuntimeError(
            "[export_binaries] spiffs image size "
            f"{filesystem.stat().st_size} != partition slot {expected_filesystem_size}"
        )

    manifest = {
        "format": 1,
        "product": "Flow.IO",
        "version": version,
        "hardware": "WaveshareESP32S3",
        "firmware": {
            "file": "firmware.bin",
            "size": firmware.stat().st_size,
            "sha256": _sha256(firmware),
        },
        "filesystem": {
            "file": "spiffs.bin",
            "size": filesystem.stat().st_size,
            "sha256": _sha256(filesystem),
        },
    }
    package = out_dir / f"flowio-{version}.zip"
    manifest_bytes = (json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8")

    # The remote manifests must be complete BEFORE a ZIP is made visible.
    # Previously these JSON files were written after the ZIP: an interrupted
    # exporter could leave a plausible but unserviceable OTA release.
    remote_manifest = {
        **manifest,
        "firmware": {**manifest["firmware"], "file": firmware.name},
        "filesystem": {**manifest["filesystem"], "file": filesystem.name},
    }
    remote_bytes = (json.dumps(remote_manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    versioned_release = out_dir / f"flowio-release-{version}.json"
    current_release = out_dir / "release.json"

    def atomic_write(path, payload):
        temporary = path.with_name(path.name + ".tmp")
        try:
            temporary.write_bytes(payload)
            temporary.replace(path)
        finally:
            temporary.unlink(missing_ok=True)

    atomic_write(versioned_release, remote_bytes)
    atomic_write(current_release, remote_bytes)

    # Write the package to a temporary name: publish it only when complete.
    # ZIP_STORED lets the browser send large images without decompression.
    temporary_package = package.with_name(package.name + ".tmp")
    try:
        with zipfile.ZipFile(temporary_package, "w", compression=zipfile.ZIP_STORED) as archive:
            archive.writestr("manifest.json", manifest_bytes)
            archive.write(firmware, "firmware.bin")
            archive.write(filesystem, "spiffs.bin")
        temporary_package.replace(package)
    finally:
        temporary_package.unlink(missing_ok=True)

    # Treat missing remote OTA manifests as a BUILD FAILURE, not a release
    # that will first fail later with HTTP 404 on a real device.
    for release_path in (versioned_release, current_release):
        if not release_path.is_file() or release_path.read_bytes() != remote_bytes:
            raise RuntimeError(
                f"[export_binaries] missing or corrupted OTA manifest: {release_path}"
            )
    with zipfile.ZipFile(package) as archive:
        if archive.namelist() != ["manifest.json", "firmware.bin", "spiffs.bin"]:
            raise RuntimeError("[export_binaries] incomplete paired OTA ZIP")
        if archive.read("manifest.json") != manifest_bytes:
            raise RuntimeError("[export_binaries] mismatched local OTA manifest")
        if archive.getinfo("firmware.bin").file_size != firmware.stat().st_size:
            raise RuntimeError("[export_binaries] firmware size mismatch in ZIP")
        if archive.getinfo("spiffs.bin").file_size != filesystem.stat().st_size:
            raise RuntimeError("[export_binaries] SPIFFS size mismatch in ZIP")

    print(f"[export_binaries] paired OTA manifest -> {versioned_release.relative_to(_project_dir())}")
    print(f"[export_binaries] current OTA manifest -> {current_release.relative_to(_project_dir())}")
    print(f"[export_binaries] release package -> {package.relative_to(_project_dir())}")



def _assert_complete_release(version):
    """Fail the *firmware build* if its OTA artifacts are incomplete."""
    out_dir = _binary_dir()
    required = (
        f"flowios3-{version}.bin",
        f"flowios3-spiffs-{version}.bin",
        f"flowio-{version}.zip",
        f"flowio-release-{version}.json",
        "release.json",
    )
    missing = [name for name in required if not (out_dir / name).is_file()]
    if missing:
        raise RuntimeError(
            "[export_binaries] INCOMPLETE OTA RELEASE: missing " +
            ", ".join(missing) +
            "; firmware + SPIFFS and both remote manifests are required"
        )
    for name in (f"flowio-release-{version}.json", "release.json"):
        manifest = json.loads((out_dir / name).read_text(encoding="utf-8"))
        if manifest.get("version") != version or (
            manifest.get("firmware", {}).get("file") != required[0]
        ) or (
            manifest.get("filesystem", {}).get("file") != required[1]
        ):
            raise RuntimeError(
                f"[export_binaries] invalid remote OTA release manifest: {name}"
            )
    print(f"[export_binaries] complete paired OTA release verified: {version}")



def _classify_artifact(software, ext, filename):
    software_name = str(software or "").strip()
    norm = software_name.lower()

    if ext == "tft":
        nextion = _parse_nextion_filename(filename)
        return {
            "category": "nextion",
            "target": "nextion",
            "kind": "nextion-tft",
            "route": "/fwupdate/nextion",
            "display_compatibility": nextion["display_compatibility"],
            "version": nextion["version"],
        }
    if norm in ("flowios3-spiffs", "esp32s3-spiffs", "waveshare-spiffs"):
        return {
            "category": "spiffs",
            "target": "spiffs",
            "kind": "esp32-spiffs",
            "route": "/fwupdate/spiffs",
        }
    if norm in ("flowios3", "esp32s3", "waveshare"):
        return {
            "category": "flowios3",
            "target": "flowios3",
            "kind": "esp32-firmware",
            "route": "/fwupdate/waveshare",
        }

    return None


def _update_manifest():
    out_dir = _binary_dir()
    now_iso = datetime.now().astimezone().isoformat(timespec="seconds")
    artifacts = {}
    newest_ts = None

    for path in sorted(out_dir.iterdir()):
        if not path.is_file():
            continue
        if path.name == "manifest.json":
            continue

        match = _ARTIFACT_RE.match(path.name)
        if not match:
            print(f"[export_binaries] skip manifest entry for '{path.name}' (format attendu: <software>-<version>.bin/tft)")
            continue

        stat = path.stat()
        mtime = datetime.fromtimestamp(stat.st_mtime).astimezone()
        mtime_iso = mtime.isoformat(timespec="seconds")
        if newest_ts is None or stat.st_mtime > newest_ts:
            newest_ts = stat.st_mtime

        software = match.group("software")
        version = match.group("version")
        ext = match.group("ext")
        try:
            spec = _classify_artifact(software, ext, path.name)
        except ValueError as exc:
            raise RuntimeError(f"artefact Nextion invalide '{path.name}': {exc}") from exc
        if spec is None:
            print(f"[export_binaries] skip manifest entry for '{path.name}'")
            continue

        if "version" in spec:
            version = spec["version"]
        entry = {
            "title": software,
            "label": software,
            "version": version,
            "build_date": mtime_iso,
            "target": spec["target"],
            "path": path.name,
            "kind": spec["kind"],
            "route": spec["route"],
            "size": stat.st_size,
            "sha256": _sha256(path),
        }
        if "display_compatibility" in spec:
            entry["display_compatibility"] = spec["display_compatibility"]
        artifacts.setdefault(spec["category"], []).append(entry)

    seen_nextion = set()
    for entry in artifacts.get("nextion", []):
        key = (entry["display_compatibility"], entry["version"])
        if key in seen_nextion:
            raise RuntimeError(
                "doublon Nextion dans le manifest: " + "/".join(key)
            )
        seen_nextion.add(key)

    manifest = {
        "schema": "flowio.firmware-manifest.v2",
        "generated_at": now_iso,
        "release": datetime.fromtimestamp(newest_ts).strftime("%Y.%m.%d") if newest_ts is not None else datetime.now().strftime("%Y.%m.%d"),
        "artifacts": artifacts,
    }

    manifest_path = out_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    rel_manifest = manifest_path.relative_to(_project_dir())
    print(f"[export_binaries] manifest updated -> {rel_manifest}")


def _copy_if_exists(src_path, dst_name):
    src = Path(str(src_path))
    if not src.exists():
        return
    dst = _binary_dir() / dst_name
    shutil.copy2(src, dst)
    print(f"[export_binaries] copied {src.name} -> {dst.relative_to(_project_dir())}")
    _update_manifest()


def _compile_nextion_for_firmware(source, target, env):
    """Separate default build target, also run on incremental 'pio run'.

    Reuses the pinned isolated nxwright pipeline. A failed Nextion compile
    must fail the overall PlatformIO invocation, not publish stale images.
    The runner compiles first and only then publishes TFT + manifest.
    """
    runner = _project_dir() / "nextion" / "scripts" / "run_nextion.py"
    print("[export_binaries] compiling Nextion HMI/TFT for combined build", flush=True)
    subprocess.run(
        [sys.executable, str(runner), "compile"],
        cwd=str(_project_dir()),
        check=True,
    )


def _export_nextion_7inch_test_candidate():
    """Stage only the model-specific 7-inch V7 TFT for local physical OTA tests.

    Both 5-inch/7-inch TFTs are compiled and checked by CI, but the
    5-inch model is still awaiting Christophe's physical validation.
    """
    filename = "FlowIO_Nextion_NX8048P070_011-7.0.0.tft"
    root = _project_dir()
    base = root / "nextion" / "tests" / "NX8048P050_011" / "7.0.0"
    candidate = base / "candidate" / filename
    app = base / "source" / "app.toml"
    variables = base / "source" / "pages" / "globals.page.toml"
    if not (candidate.is_file() and app.is_file() and variables.is_file()):
        raise RuntimeError("Nextion 7-inch V7 candidate or version source is missing")
    if 'name = "FlowIO_Nextion_NX8048P050_011-7.0.0"' not in app.read_text(encoding="utf-8"):
        raise RuntimeError("Nextion shared HMI app name is not 7.0.0")
    if 'txt = "7.0.0"' not in variables.read_text(encoding="utf-8"):
        raise RuntimeError("Nextion shared HMI vaVersion is not 7.0.0")
    with candidate.open("rb") as stream:
        header = stream.read(0x32)
    if len(header) < 0x32 or struct.unpack_from("<HH", header, 0x0c) != (800, 480):
        raise RuntimeError("Nextion 7-inch candidate has wrong 800x480 dimensions")
    if header[0x2e:0x32] != bytes.fromhex("a7ba27da"):
        raise RuntimeError("Nextion 7-inch candidate has wrong embedded hardware ID")
    if not 4096 <= candidate.stat().st_size <= 6 * 1024 * 1024:
        raise RuntimeError("Nextion 7-inch candidate size is unsafe for OTA")
    output = _binary_dir() / filename
    temporary = output.with_name(output.name + ".nextion-tmp")
    try:
        shutil.copy2(candidate, temporary)
        temporary.replace(output)
    finally:
        temporary.unlink(missing_ok=True)
    if _sha256(output) != _sha256(candidate):
        raise RuntimeError("Nextion 7-inch test candidate copy SHA-256 mismatch")
    print("[export_binaries] staged 7-inch V7 candidate for local OTA testing")


def _export_nextion_release():
    version = _resolve_define_version("TFT_FIRMW")
    release_dir = _project_dir() / "nextion" / "releases" / version
    if not release_dir.is_dir():
        raise RuntimeError(f"release Nextion introuvable: {release_dir}")

    tft_files = sorted(release_dir.glob("*.tft"))
    if not tft_files:
        raise RuntimeError(f"aucun artefact TFT dans: {release_dir}")
    for src in tft_files:
        parsed = _parse_nextion_filename(src.name)
        if parsed["version"] != version:
            raise RuntimeError(
                f"version TFT incohérente pour '{src.name}': {parsed['version']} != {version}"
            )
        dst = _binary_dir() / src.name
        shutil.copy2(src, dst)
        print(f"[export_binaries] copied {src.name} -> {dst.relative_to(_project_dir())}")
    if version == "7.0.0":
        _export_nextion_7inch_test_candidate()
    _update_manifest()


def _export_program_bin(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    env_name = env.subst("$PIOENV")
    fw_version = _resolve_firmware_version()

    if env_name == _WAVESHARE_ENV:
        _copy_if_exists(build_dir / "firmware.bin", f"flowios3-{fw_version}.bin")
        _write_release_package(fw_version)
        _assert_complete_release(fw_version)
        # TFT is built by the independent default 'nextion' target. Keeping
        # it separate also handles an incremental build with no ESP32 relink.


def _export_spiffs_bin(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    env_name = env.subst("$PIOENV")
    fw_version = _resolve_firmware_version()
    if env_name == _WAVESHARE_ENV:
        _copy_if_exists(build_dir / "spiffs.bin", f"flowios3-spiffs-{fw_version}.bin")
        _write_release_package(fw_version)
        return


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", _export_program_bin)

# The platform normally creates the filesystem target only for `buildfs` or
# `uploadfs`. Register the same builder here so a clean firmware build always
# has both images before the release ZIP export runs.
if env.subst("$PIOENV") == _WAVESHARE_ENV:
    release_filesystem = env.DataToBin("$BUILD_DIR/spiffs", "$PROJECT_DATA_DIR")
    env.AlwaysBuild(release_filesystem)
    env.Depends("$BUILD_DIR/${PROGNAME}.bin", release_filesystem)

    # platformio.ini defaults to 'buildprog, nextion'. A separate target
    # avoids skipping HMI changes when firmware.bin itself is up to date.
    # An explicit dependency makes the HTTP-release manifest publish last.
    env.AddCustomTarget(
        name="nextion",
        # Ensure firmware/SPIFFS export completes before the final
        # Nextion manifest is published (also when SCons is parallel).
        dependencies="$BUILD_DIR/${PROGNAME}.bin",
        actions=_compile_nextion_for_firmware,
        title="Nextion HMI + TFT + manifest",
        description="Build the 3.5in Nextion and publish TFT + manifest into binary/",
        always_build=True,
    )

env.AddPostAction("$BUILD_DIR/spiffs.bin", _export_spiffs_bin)
, variables.read_text(encoding="utf-8")):
        raise RuntimeError("Nextion 5/7 globals.vaVersion still reports 6.0")
    # Fail closed: verify the embedded hardware identity and dimensions.
    with candidate.open("rb") as stream:
        header = stream.read(0x32)
    if len(header) < 0x32 or struct.unpack_from("<HH", header, 0x0c) != (800, 480):
        raise RuntimeError("Nextion 7-inch candidate has incorrect 800x480 resolution")
    if header[0x2e:0x32] != bytes.fromhex("a7ba27da"):
        raise RuntimeError("Nextion 7-inch candidate embeds the wrong hardware model")
    if not 4096 <= candidate.stat().st_size <= 6 * 1024 * 1024:
        raise RuntimeError("Nextion 7-inch candidate exceeds OTA size or is too small")
    output = _binary_dir() / filename
    temp = output.with_name(output.name + ".nextion-tmp")
    try:
        shutil.copy2(candidate, temp)
        temp.replace(output)
    finally:
        temp.unlink(missing_ok=True)
    if _sha256(output) != _sha256(candidate):
        raise RuntimeError("Nextion 7-inch candidate SHA-256 copy mismatch")
    print(f"[export_binaries] TEST 7-inch Nextion candidate -> {output.relative_to(root)}"
          " (5-inch remains unvalidated and is NOT OTA-published)")


def _export_nextion_release():
    version = _resolve_define_version("TFT_FIRMW")
    release_dir = _project_dir() / "nextion" / "releases" / version
    if not release_dir.is_dir():
        raise RuntimeError(f"release Nextion introuvable: {release_dir}")

    tft_files = sorted(release_dir.glob("*.tft"))
    if not tft_files:
        raise RuntimeError(f"aucun artefact TFT dans: {release_dir}")
    for src in tft_files:
        parsed = _parse_nextion_filename(src.name)
        if parsed["version"] != version:
            raise RuntimeError(
                f"version TFT incohérente pour '{src.name}': {parsed['version']} != {version}"
            )
        dst = _binary_dir() / src.name
        shutil.copy2(src, dst)
        print(f"[export_binaries] copied {src.name} -> {dst.relative_to(_project_dir())}")
    _update_manifest()


def _export_program_bin(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    env_name = env.subst("$PIOENV")
    fw_version = _resolve_firmware_version()

    if env_name == _WAVESHARE_ENV:
        _copy_if_exists(build_dir / "firmware.bin", f"flowios3-{fw_version}.bin")
        _write_release_package(fw_version)
        _assert_complete_release(fw_version)
        # TFT is built by the independent default 'nextion' target. Keeping
        # it separate also handles an incremental build with no ESP32 relink.


def _export_spiffs_bin(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    env_name = env.subst("$PIOENV")
    fw_version = _resolve_firmware_version()
    if env_name == _WAVESHARE_ENV:
        _copy_if_exists(build_dir / "spiffs.bin", f"flowios3-spiffs-{fw_version}.bin")
        _write_release_package(fw_version)
        return


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", _export_program_bin)

# The platform normally creates the filesystem target only for `buildfs` or
# `uploadfs`. Register the same builder here so a clean firmware build always
# has both images before the release ZIP export runs.
if env.subst("$PIOENV") == _WAVESHARE_ENV:
    release_filesystem = env.DataToBin("$BUILD_DIR/spiffs", "$PROJECT_DATA_DIR")
    env.AlwaysBuild(release_filesystem)
    env.Depends("$BUILD_DIR/${PROGNAME}.bin", release_filesystem)

    # platformio.ini defaults to 'buildprog, nextion'. A separate target
    # avoids skipping HMI changes when firmware.bin itself is up to date.
    # An explicit dependency makes the HTTP-release manifest publish last.
    env.AddCustomTarget(
        name="nextion",
        # Ensure firmware/SPIFFS export completes before the final
        # Nextion manifest is published (also when SCons is parallel).
        dependencies="$BUILD_DIR/${PROGNAME}.bin",
        actions=_compile_nextion_for_firmware,
        title="Nextion HMI + TFT + manifest",
        description="Build the 3.5in Nextion and publish TFT + manifest into binary/",
        always_build=True,
    )

env.AddPostAction("$BUILD_DIR/spiffs.bin", _export_spiffs_bin)
