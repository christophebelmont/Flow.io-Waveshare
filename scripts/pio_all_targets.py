"""PlatformIO opt-in aggregate target for Flow.io's three independent builds.

"pio run" keeps the Waveshare-only default. "pio run -e all"
compiles both ESP32 firmwares and republishes already-built Nextion TFTs.
Do not add this environment to default_envs, or change individual targets.
"""
from pathlib import Path
import subprocess
import sys

Import("env")

PROJECT_ROOT = Path(env.subst("$PROJECT_DIR")).resolve()

BUILD_ENVS = (
    "Flowio-waveshare-esp32-s3",
    "NextionRemoteDisplay",
)


def _build_all(source, target, env):
    for index, name in enumerate(BUILD_ENVS, start=1):
        command = [sys.executable, "-m", "platformio", "run", "-e", name]
        print(f"[ALL] ({index}/{len(BUILD_ENVS)}) Building {name}", flush=True)
        subprocess.run(command, cwd=str(PROJECT_ROOT), check=True)
        if name == "Flowio-waveshare-esp32-s3":
            # Reuse the THREE tracked TFT releases; never run nxwright here.
            print("[ALL] Refreshing existing Nextion TFTs and OTA manifest", flush=True)
            subprocess.run([sys.executable, "-m", "platformio", "run",
                            "-e", "nextion", "-t", "manifest"],
                           cwd=str(PROJECT_ROOT), check=True)

    # A successful compilation is not sufficient if either OTA/Nextion
    # manifest is missing, stale or points to a different firmware image.
    print("[ALL] Validating both release manifests and every artifact", flush=True)
    subprocess.run(
        [
            sys.executable,
            str(PROJECT_ROOT / "scripts" / "verify_release_manifests.py"),
            "--scope", "all",
        ],
        cwd=str(PROJECT_ROOT),
        check=True,
    )
    print("[ALL] PASS: Flow.io/SPIFFS, Nextion manifest (no compile), RemoteDisplay", flush=True)


env.AddCustomTarget(
    name="build_all",
    dependencies=None,
    actions=_build_all,
    title="Full Flow.io + Nextion + RemoteDisplay build",
    description="Build both ESP32 targets; reuse 3 Nextion TFTs; verify OTA manifests",
)
