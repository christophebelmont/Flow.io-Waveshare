from datetime import datetime, timezone
import csv
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import sys
import zipfile

scripts_dir = str(Path.cwd() / "scripts")
if scripts_dir not in sys.path:
    sys.path.insert(0, scripts_dir)

from version_utils import normalize_config_string

Import("env")

# Export and manifest-only workflows share a single, SHA-pinned candidate
# selection. The PlatformIO env exists ONLY after Import("env") in SCons.
# SCons extra_scripts execute without __file__, so use $PROJECT_DIR.
sys.path.insert(0, str(Path(env.subst("$PROJECT_DIR")) / "nextion" / "scripts"))
from nextion_tft_selection import selected_nextion_sources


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
    # This firmware runs on a separate classic ESP32, never on Waveshare.
    if norm == "flowio_remotedisplay_esp32" and ext == "bin":
        return {
            "category": "remote-display",
            "target": "remote-display",
            "kind": "esp32-firmware",
            "route": "/api/system/firmware",
        }

    return None


def _local_manifest_path():
    """Ignored diagnostics catalogue for an ordinary ESP32/SPIFFS build.

    The HTTP catalogue binary/manifest.json is generated and Git-ignored.
    .pio/local-release/manifest.json is an identical diagnostic mirror.
    The tracked Nextion publication snapshot lives separately under nextion/.
    """
    return _project_dir() / ".pio" / "local-release" / "manifest.json"


def _mirror_live_manifest(manifest_path: Path):
    """Keep ignored diagnostics byte-identical with the HTTP catalogue."""
    local = _local_manifest_path()
    if local == manifest_path:
        return
    data = manifest_path.read_bytes()
    if local.is_file() and local.read_bytes() == data:
        return
    local.parent.mkdir(parents=True, exist_ok=True)
    temporary = local.with_name("manifest.json.tmp")
    try:
        temporary.write_bytes(data)
        temporary.replace(local)
    finally:
        temporary.unlink(missing_ok=True)


def _update_manifest(*, destination=None, nextion_only=False, publish_full=False):
    """Regenerate the live HTTP OTA catalogue from actual local artifacts.

    binary/manifest.json is intentionally untracked, so every firmware build
    can publish fresh SHA-256 metadata without blocking git pull. An optional
    destination remains available for isolated tests and release snapshots.
    """
    out_dir = _binary_dir()
    live_manifest = out_dir / "manifest.json"
    manifest_path = Path(destination) if destination is not None else live_manifest
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    # Preserve build dates for unchanged artifacts, including clean checkouts
    # where only the versioned Nextion publication snapshot is present.
    previous_source = (manifest_path if manifest_path.is_file() else
                       live_manifest if live_manifest.is_file() else
                       _project_dir() / "nextion" / "ota-published-manifest.json")
    previous = {}
    try:
        raw_previous = previous_source.read_bytes()
    except FileNotFoundError:
        raw_previous = None

    if raw_previous is not None:
        try:
            candidate = json.loads(raw_previous.decode("utf-8"))
            if (not isinstance(candidate, dict)
                    or not isinstance(candidate.get("artifacts"), dict)
                    or any(not isinstance(items, list)
                           for items in candidate["artifacts"].values())):
                raise ValueError("invalid manifest structure")
            previous = candidate
        except (ValueError, UnicodeDecodeError) as error:
            # Do not let a malformed previous manifest block a valid firmware
            # build. Save the original bytes outside tracked release outputs.
            recovery_dir = _project_dir() / ".pio" / "manifest-recovery"
            recovery_dir.mkdir(parents=True, exist_ok=True)
            fingerprint = hashlib.sha256(raw_previous).hexdigest()
            backup = recovery_dir / f"manifest-invalid-{fingerprint}.json"
            if not backup.exists():
                backup.write_bytes(raw_previous)
            print(f"[export_binaries] invalid prior manifest ({error}); "
                  f"backed up to {backup.relative_to(_project_dir())}; "
                  "rebuilding from verified binaries")
    previous_entries = {
        (entry["path"], entry["sha256"]): entry
        for entries in previous.get("artifacts", {}).values()
        for entry in entries
        if isinstance(entry, dict) and isinstance(entry.get("path"), str)
        and isinstance(entry.get("sha256"), str)
    }
    now = datetime.now(timezone.utc)
    now_iso = now.isoformat(timespec="seconds")
    artifacts = {}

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
        digest = _sha256(path)
        prior = previous_entries.get((path.name, digest), {})
        entry = {
            "title": software,
            "label": software,
            "version": version,
            "build_date": prior.get("build_date") or now_iso,
            "target": spec["target"],
            "path": path.name,
            "kind": spec["kind"],
            "route": spec["route"],
            "size": stat.st_size,
            "sha256": digest,
        }
        if "display_compatibility" in spec:
            entry["display_compatibility"] = spec["display_compatibility"]
        artifacts.setdefault(spec["category"], []).append(entry)

    if not (nextion_only and previous.get("schema") == "flowio.firmware-manifest.v2"):
        # A Flow.io/SPIFFS-only build must remain independent of RemoteDisplay.
        # An old NextionRemoteDisplay/binary/manifest.json may survive from a
        # previous 0.7.2 build even when binary/ contains no RemoteDisplay image.
        # In that case do NOT advertise the stale release or fail the S3 build.
        # The RemoteDisplay exporter validates/re-publishes the correct image when
        # its own environment is built; the final -e all verifies both manifests.
        remote_entries = artifacts.get("remote-display", [])
        remote_descriptor = _project_dir() / "NextionRemoteDisplay" / "binary" / "manifest.json"
        if remote_entries and remote_descriptor.is_file():
            descriptor = json.loads(remote_descriptor.read_text(encoding="utf-8"))
            fw = descriptor.get("firmware", {})
            version = descriptor.get("version")
            expected_name = f"FlowIO_RemoteDisplay_ESP32-{version}.bin"
            if (descriptor.get("schema") != "flowio.remote-display.firmware.v1"
                    or not isinstance(version, str)
                    or re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version) is None
                    or not isinstance(fw, dict)
                    or fw.get("file") != expected_name
                    or not isinstance(fw.get("size"), int)
                    or not isinstance(fw.get("sha256"), str)):
                raise RuntimeError("[export_binaries] invalid active RemoteDisplay manifest")
            named = [entry for entry in remote_entries if entry["path"] == expected_name]
            if not named:
                # The S3 is built first by -e all. Keep any unrelated, older or
                # newer .bin on disk but do not expose it as a valid OTA choice.
                print(f"[export_binaries] RemoteDisplay {version} not yet published "
                      f"to binary/; omit remote-display until its own build")
                artifacts.pop("remote-display", None)
            else:
                current = [entry for entry in named
                           if (entry["version"] == version
                               and entry["size"] == fw["size"]
                               and entry["sha256"] == fw["sha256"])]
                if len(current) != 1:
                    # The named file exists, but does NOT match its descriptor:
                    # never silently publish corrupted or mismatched firmware.
                    raise RuntimeError(
                        "[export_binaries] active RemoteDisplay SHA/size mismatch: "
                        + expected_name)
                if len(remote_entries) != 1:
                    print(f"[export_binaries] selected active RemoteDisplay {version}; "
                          f"ignored {len(remote_entries) - 1} archived firmware version(s)")
                artifacts["remote-display"] = current
        elif not remote_entries:
            # A stale standalone manifest without the shared firmware is normal
            # on Windows, a fresh checkout, and an independent Flow.io-only build.
            if remote_descriptor.is_file():
                print("[export_binaries] RemoteDisplay not built yet: "
                      "skipping stale standalone manifest (no binary/ firmware)")
        elif len(remote_entries) > 1:
            raise RuntimeError(
                "[export_binaries] multiple RemoteDisplay binaries without an active "
                "RemoteDisplay/binary/manifest.json: cannot select OTA image safely")

    seen_nextion = set()
    for entry in artifacts.get("nextion", []):
        key = (entry["display_compatibility"], entry["version"])
        if key in seen_nextion:
            raise RuntimeError(
                "doublon Nextion dans le manifest: " + "/".join(key)
            )
        seen_nextion.add(key)

    if nextion_only and previous.get("schema") == "flowio.firmware-manifest.v2":
        # binary/ is shared by Nextion and the ESP32+SPIFFS toolchain. A local
        # firmware build may have produced new .bin bytes, but a Nextion-only
        # compilation must never promote those uncommitted outputs into the
        # published OTA catalogue. Keep every non-Nextion entry exactly as it
        # was committed (including its original timestamp and SHA-256).
        saved = previous["artifacts"]
        new_nextion = artifacts.get("nextion", [])
        artifacts = {
            category: new_nextion if category == "nextion" else entries
            for category, entries in saved.items()
        }
        if "nextion" not in artifacts:
            artifacts = {"nextion": new_nextion, **artifacts}

    # A checkout changes filesystem timestamps, not the identity of an artifact.
    if (previous.get("schema") == "flowio.firmware-manifest.v2"
            and previous.get("artifacts") == artifacts
            and previous.get("generated_at") and previous.get("release")):
        print("[export_binaries] manifest unchanged")
        if manifest_path == live_manifest:
            _mirror_live_manifest(manifest_path)
        return

    manifest = {
        "schema": "flowio.firmware-manifest.v2",
        "generated_at": now_iso,
        "release": now.strftime("%Y.%m.%d"),
        "artifacts": artifacts,
    }

    temporary = manifest_path.with_name("manifest.json.tmp")
    try:
        temporary.write_bytes((json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))
        temporary.replace(manifest_path)
    finally:
        temporary.unlink(missing_ok=True)
    if manifest_path == live_manifest:
        _mirror_live_manifest(manifest_path)
    rel_manifest = manifest_path.relative_to(_project_dir())
    print(f"[export_binaries] manifest updated -> {rel_manifest}")


def _copy_if_exists(src_path, dst_name, *, manifest_destination=None):
    src = Path(str(src_path))
    if not src.exists():
        return
    dst = _binary_dir() / dst_name
    shutil.copy2(src, dst)
    print(f"[export_binaries] copied {src.name} -> {dst.relative_to(_project_dir())}")
    # The caller generates the catalogue after the complete OTA package is ready.


def _export_nextion_release(*, manifest_destination=None):
    """Export all model-specific 7.0.0 TFTs from the shared DEV release.

    DEV is a test branch, so the 5-inch TFT is exported while Christophe's
    real hardware test remains pending. Firmware always selects a TFT by
    strictly detected model; never rename or swap a TFT image.
    """
    version = _resolve_define_version("TFT_FIRMW")
    release_dir = _project_dir() / "nextion" / "releases" / version
    if not release_dir.is_dir():
        raise RuntimeError(f"release Nextion introuvable: {release_dir}")

    tft_files = sorted(release_dir.glob("*.tft"))
    if not tft_files:
        raise RuntimeError(f"aucun artefact TFT dans: {release_dir}")
    if version == "7.0.0":
        expected = {
            "NX4832K035_011": "FlowIO_Nextion_NX4832K035_011-7.0.0.tft",
            "NX8048P050_011": "FlowIO_Nextion_NX8048P050_011-7.0.0.tft",
            "NX8048P070_011": "FlowIO_Nextion_NX8048P070_011-7.0.0.tft",
        }
        got = {_parse_nextion_filename(p.name)["display_compatibility"]: p.name for p in tft_files}
        if got != expected or len(tft_files) != 3:
            raise RuntimeError(f"release Nextion 7.0.0 incomplete: {got}; expected: {expected}")
        # A filename alone cannot prove that the correct hardware was built.
        device_ids = {
            "NX8048P050_011": bytes.fromhex("883d9555"),
            "NX8048P070_011": bytes.fromhex("a7ba27da"),
        }
        for model, device_id in device_ids.items():
            src = release_dir / expected[model]
            with src.open("rb") as stream:
                header = stream.read(0x32)
            if (len(header) < 0x32
                    or struct.unpack_from("<HH", header, 0x0c) != (800, 480)
                    or header[0x2e:0x32] != device_id):
                raise RuntimeError(f"Nextion 7.0.0 TFT incompatible with {model}")
            if not 4096 <= src.stat().st_size <= 6 * 1024 * 1024:
                raise RuntimeError(f"Nextion 7.0.0 TFT invalid/too large: {src.name}")

    # On the dedicated feature branch all three model-specific sources may
    # be selected. Validate every selected HMI/TFT before mutating binary/.
    active_sources = selected_nextion_sources(_project_dir(), version)
    selected_files = [
        active_sources.get(_parse_nextion_filename(src.name)["display_compatibility"], src)
        for src in tft_files
    ]
    if active_sources:
        print("[export_binaries] TEST candidate TFTs selected: "
              + ", ".join(sorted(active_sources)), flush=True)

    # Rehydrate historical OTA releases on a clean clone too. All canonical
    # files remain versioned outside the generated binary/ directory.
    sources = [(src, version) for src in selected_files]
    for folder in sorted(release_dir.parent.iterdir()):
        if folder != release_dir and folder.is_dir():
            sources.extend((src, folder.name) for src in sorted(folder.glob("*.tft")))
    for src, expected_version in sources:
        parsed = _parse_nextion_filename(src.name)
        if parsed["version"] != expected_version:
            raise RuntimeError(
                f"version TFT incohérente pour '{src.name}': {parsed['version']} != {expected_version}"
            )
        dst = _binary_dir() / src.name
        # Writing to a temp file prevents a manifest from pointing to a
        # partially copied TFT. A copy failure is a build failure.
        source_hash = _sha256(src)
        if not dst.is_file() or _sha256(dst) != source_hash:
            temp = dst.with_name(dst.name + ".nextion-tmp")
            try:
                shutil.copy2(src, temp)
                temp.replace(dst)
            finally:
                temp.unlink(missing_ok=True)
        if _sha256(dst) != source_hash:
            raise RuntimeError(f"Nextion TFT SHA mismatch: {src.name}")
        print(f"[export_binaries] verified {src.name} -> {dst.relative_to(_project_dir())}")
    _update_manifest(destination=manifest_destination)



def _ensure_missing_nextion_tfts():
    """Publish checked-in TFT releases when building Flow.io alone, no TFT compile.

    A native Nextion build replaces the 3.5-inch TFT afterwards. Existing local
    TFTs are preserved, so an incremental S3 build cannot downgrade them.
    """
    version = _resolve_define_version("TFT_FIRMW")
    release = _project_dir() / "nextion" / "releases" / version
    # Fail closed even when a previous binary exists; validate the opt-in
    # candidates so this fallback helper cannot mask a broken candidate.
    active_sources = selected_nextion_sources(_project_dir(), version)
    binary = _binary_dir()
    required_models = ("NX4832K035_011", "NX8048P050_011", "NX8048P070_011")
    missing = []
    for model in required_models:
        name = f"FlowIO_Nextion_{model}-{version}.tft"
        dst = binary / name
        if not dst.is_file() or dst.stat().st_size == 0:
            missing.append(name)
    if not missing:
        return
    if not release.is_dir():
        raise RuntimeError(f"[export_binaries] cannot complete OTA manifest: missing Nextion release {release}")
    # Reuse existing validation for TFT model IDs and size, but do not replace
    # a local nxwright-generated image already present in binary/.
    for name in missing:
        src = active_sources.get(_parse_nextion_filename(name)["display_compatibility"], release / name)
        if not src.is_file() or not 4096 <= src.stat().st_size <= 6 * 1024 * 1024:
            raise RuntimeError(f"[export_binaries] missing or invalid TFT release: {name}")
        tmp = (binary / name).with_suffix(".tft.nextion-tmp")
        try:
            shutil.copyfile(src, tmp)
            tmp.replace(binary / name)
        finally:
            tmp.unlink(missing_ok=True)
        if _sha256(binary / name) != _sha256(src):
            raise RuntimeError(f"[export_binaries] copied TFT hash mismatch: {name}")
        print(f"[export_binaries] reused checked-in Nextion TFT: {name}")

def _export_program_bin(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    env_name = env.subst("$PIOENV")
    fw_version = _resolve_firmware_version()

    if env_name == _WAVESHARE_ENV:
        _copy_if_exists(build_dir / "firmware.bin", f"flowios3-{fw_version}.bin")
        _write_release_package(fw_version)
        _assert_complete_release(fw_version)
        # A standalone firmware build still needs a complete, verified
        # three-model Nextion manifest; never rebuild Nextion as a side effect.
        _export_nextion_release()


def _export_spiffs_bin(source, target, env):
    build_dir = Path(env.subst("$BUILD_DIR"))
    env_name = env.subst("$PIOENV")
    fw_version = _resolve_firmware_version()
    if env_name == _WAVESHARE_ENV:
        _copy_if_exists(build_dir / "spiffs.bin", f"flowios3-spiffs-{fw_version}.bin")
        _write_release_package(fw_version)
        _update_manifest()
        return


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", _export_program_bin)

# The platform normally creates the filesystem target only for `buildfs` or
# `uploadfs`. Register the same builder here so a clean firmware build always
# has both images before the release ZIP export runs.
if env.subst("$PIOENV") == _WAVESHARE_ENV:
    release_filesystem = env.DataToBin("$BUILD_DIR/spiffs", "$PROJECT_DATA_DIR")
    # Rebuild SPIFFS when its staged bytes change, including deletions.
    content_hash = env.get("FLOW_SPIFFS_CONTENT_SHA256")
    if not content_hash:
        raise RuntimeError("SPIFFS staging signature missing")
    env.Depends(release_filesystem, env.Value(content_hash))
    env.Depends("$BUILD_DIR/${PROGNAME}.bin", release_filesystem)

env.AddPostAction("$BUILD_DIR/spiffs.bin", _export_spiffs_bin)

# On the dedicated dual-Home test branch, a bare 'pio run' can be a cache
# hit: SCons will not execute firmware.bin PostActions if firmware.bin did
# not change. Reconcile the small OTA catalogue at construction time too,
# so switching branches or an old binary/ directory never leaves old Origin
# TFTs advertised after an apparently successful no-op firmware command.
# Normal dev/upstream builds have no ACTIVE.json and are completely unaffected.
if (env.subst("$PIOENV") == _WAVESHARE_ENV and
        (_project_dir() / "nextion/candidates/dual-home-7.0.0/ACTIVE.json").is_file()):
    _export_nextion_release()

