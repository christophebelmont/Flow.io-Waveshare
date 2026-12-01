"""PlatformIO opt-in aggregate target for Flow.io's independent builds.

"pio run" keeps the Waveshare-only default. "pio run -e all" compiles
both ESP32 firmwares and republishes existing Nextion TFTs.

PlatformIO automatically *cleans the entire environment* when files are added
or removed from src/, even if only one new .cpp needs compilation. Git pulls
frequently add source files, so retain SCons objects after a previously
successful, compatible build. Re-enable PlatformIO's normal auto-clean when
any build configuration/toolchain input changes.

The timestamped FirmwareVersion.cpp rebuild stays unchanged and mandatory.
"""
from pathlib import Path
import hashlib
import importlib.metadata
import json
import os
import subprocess
import sys

Import("env")

PROJECT_ROOT = Path(env.subst("$PROJECT_DIR")).resolve()

BUILD_ENVS = (
    "Flowio-waveshare-esp32-s3",
    "NextionRemoteDisplay",
)

# Only inputs that may change the *global* compiler/linker environment are
# included. Do not hash src/ or the git commit: SCons incrementally tracks
# source and header changes, and a commit alone must not flush library caches.
BUILD_CONFIGURATION_FILES = (
    "platformio.ini",
    "partition_waveshare_ota_16mb.csv",
    "NextionRemoteDisplay/partitions_remote_display.csv",
    "scripts/memory_diagnostics_build.py",
    "scripts/generate_build_version.py",
    "NextionRemoteDisplay/scripts/platformio_remote_display.py",
    "NextionRemoteDisplay/scripts/generate_build_version.py",
)

BUILD_ENVIRONMENT_VARIABLES = (
    "FLOW_MEMORY_DIAGNOSTICS",
    "PLATFORMIO_BUILD_FLAGS",
    "PLATFORMIO_SRC_BUILD_FLAGS",
    "PLATFORMIO_BUILD_UNFLAGS",
    "PLATFORMIO_CORE_DIR",
    "PLATFORMIO_PLATFORM",
    "PLATFORMIO_FRAMEWORK",
)


def _build_signature():
    digest = hashlib.sha256()
    for name in BUILD_CONFIGURATION_FILES:
        path = PROJECT_ROOT / name
        digest.update(name.encode("utf-8") + b"\0")
        digest.update(path.read_bytes() if path.is_file() else b"<missing>")
        digest.update(b"\0")
    for name in BUILD_ENVIRONMENT_VARIABLES:
        digest.update(name.encode("utf-8") + b"=")
        digest.update(os.environ.get(name, "<unset>").encode("utf-8"))
        digest.update(b"\0")
    # A different PlatformIO Core/Python environment may use a different
    # compiler command, SCons ABI or package resolver.
    try:
        version = importlib.metadata.version("platformio")
    except importlib.metadata.PackageNotFoundError:
        version = "unknown"
    digest.update(f"pio={version};py={sys.version};exe={sys.executable}".encode("utf-8"))
    git_head = PROJECT_ROOT / ".git" / "HEAD"
    if git_head.is_file():
        # Include branch identity, NOT the commit SHA. A git pull on the
        # current test branch must not count as a configuration change.
        digest.update(git_head.read_bytes())
    return digest.hexdigest()


def _stamp_path(name):
    # Not inside .pio/build/: the outer native "all" environment may
    # auto-clean its own directory after a git pull.
    return PROJECT_ROOT / ".pio" / "incremental-all" / f"{name}.json"


def _cached_build_compatible(name, signature):
    stamp = _stamp_path(name)
    compiled = PROJECT_ROOT / ".pio" / "build" / name / "firmware.elf"
    if not stamp.is_file() or not compiled.is_file():
        return False
    try:
        saved = json.loads(stamp.read_text(encoding="utf-8"))
        return saved.get("signature") == signature
    except (ValueError, OSError):
        return False


def _save_successful_build(name, signature):
    stamp = _stamp_path(name)
    stamp.parent.mkdir(parents=True, exist_ok=True)
    temporary = stamp.with_suffix(".tmp")
    temporary.write_text(json.dumps({"signature": signature}) + "\n", encoding="utf-8")
    temporary.replace(stamp)


def _build_all(source, target, env):
    for index, name in enumerate(BUILD_ENVS, start=1):
        signature = _build_signature()
        incremental = _cached_build_compatible(name, signature)
        command = [sys.executable, "-m", "platformio", "run", "-e", name]
        if incremental:
            # Official PlatformIO flag: skip the *structural* auto-clean while
            # allowing SCons to rebuild changed .cpp/.h and relink normally.
            command.append("--disable-auto-clean")
        print(
            f"[ALL] ({index}/{len(BUILD_ENVS)}) Building {name} "
            f"({ 'incremental objects retained' if incremental else 'normal auto-clean safety' })",
            flush=True,
        )
        subprocess.run(command, cwd=str(PROJECT_ROOT), check=True)
        _save_successful_build(name, signature)

        if name == "Flowio-waveshare-esp32-s3":
            # Reuse the THREE tracked TFT releases; never run nxwright here.
            print("[ALL] Refreshing existing Nextion TFTs and OTA manifest", flush=True)
            subprocess.run([sys.executable, "-m", "platformio", "run",
                            "-e", "nextion", "-t", "manifest"],
                           cwd=str(PROJECT_ROOT), check=True)

    # A complete local build is NOT a Git publication. Rebuild the ignored
    # catalogue even when the RemoteDisplay post-action was skipped by SCons.
    import runpy
    class _ReleaseEnv(dict):
        def subst(self, key):
            return {"$PROJECT_DIR": str(PROJECT_ROOT),
                    "$PIOENV": "all-release"}.get(key, key)
        def AddPostAction(self, *args, **kwargs):
            pass
    exports = runpy.run_path(
        str(PROJECT_ROOT / "scripts" / "export_binaries.py"),
        init_globals={"Import": lambda _name: None, "env": _ReleaseEnv()},
    )
    exports["_sync_remote_release"]()
    exports["_update_manifest"](destination=exports["_local_manifest_path"]())

    # A successful compilation is not sufficient if either OTA/Nextion
    # manifest is missing, stale or points to a different firmware image.
    print("[ALL] Validating both release manifests and every artifact", flush=True)
    subprocess.run(
        [
            sys.executable,
            str(PROJECT_ROOT / "scripts" / "verify_release_manifests.py"),
            "--scope", "all", "--local",
        ],
        cwd=str(PROJECT_ROOT),
        check=True,
    )
    print("[ALL] PASS: Flow.io/SPIFFS, Nextion manifest (no compile), RemoteDisplay", flush=True)


env.AddCustomTarget(
    name="build_all",
    dependencies=None,
    actions=_build_all,
    title="Incremental Flow.io + Nextion + RemoteDisplay build",
    description="Retain safe ESP32 object caches; reuse 3 Nextion TFTs; verify OTA manifests",
)
