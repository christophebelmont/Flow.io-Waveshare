"""PlatformIO opt-in aggregate target for Flow.io's three independent builds.

"pio run" keeps the Waveshare-only default. "pio run -e all" runs the
existing environments sequentially, with their own PlatformIO configurations.
Do not add this environment to default_envs, or change individual targets.
"""
from pathlib import Path
import subprocess
import sys

Import("env")

PROJECT_ROOT = Path(env.subst("$PROJECT_DIR")).resolve()

BUILD_ENVS = (
    "Flowio-waveshare-esp32-s3",
    "nextion",
    "NextionRemoteDisplay",
)


def _build_all(source, target, env):
    for index, name in enumerate(BUILD_ENVS, start=1):
        command = [sys.executable, "-m", "platformio", "run", "-e", name]
        print(f"[ALL] ({index}/{len(BUILD_ENVS)}) Building {name}", flush=True)
        subprocess.run(command, cwd=str(PROJECT_ROOT), check=True)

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
    print("[ALL] PASS: Flow.io/SPIFFS, Nextion and RemoteDisplay", flush=True)


env.AddCustomTarget(
    name="build_all",
    dependencies=None,
    actions=_build_all,
    title="Full Flow.io + Nextion + RemoteDisplay build",
    description="Build the three independent environments and verify both OTA manifests",
)
