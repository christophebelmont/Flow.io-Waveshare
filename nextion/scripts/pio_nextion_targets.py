"""PlatformIO entry point for the Nextion 7.0.0 three-model dev test release.

Registered only by [env:nextion]. Neither target builds ESP32/SPIFFS.
The default target compiles both HMI families with independent caches and
exports all three model-specific TFTs. 'manifest' only exports verified
local outputs or tracked releases.
"""
Import("env")

from pathlib import Path
import subprocess
import sys

project_dir = Path(env.subst("$PROJECT_DIR")).resolve()
runner = project_dir / "nextion" / "scripts" / "run_nextion.py"


def _invoke(mode):
    def action(source, target, env):
        print(f"[NEXTION] mode={mode}; ESP32/SPIFFS build disabled")
        subprocess.run(
            [sys.executable, str(runner), mode],
            cwd=str(project_dir),
            check=True,
        )
    return action


env.AddCustomTarget(
    name="nextion",
    dependencies=None,
    actions=_invoke("compile"),
    title="Nextion HMI + TFT",
    description="Build both HMI families with cache; export all three TFTs and manifest",
)
env.AddCustomTarget(
    name="manifest",
    dependencies=None,
    actions=_invoke("manifest"),
    title="Nextion manifest",
    description="Quickly copy the existing 7.0.0 Nextion TFT and regenerate binary/manifest.json",
)

env.AddCustomTarget(
    name="sync",
    dependencies=None,
    actions=_invoke("sync"),
    title="Nextion sync",
    description="Import Editor changes, validate and publish all three model releases locally",
)

env.AddCustomTarget(
    name="force",
    dependencies=None,
    actions=_invoke("force"),
    title="Nextion force",
    description="Rebuild all three models from nxwright sources without provenance or cache; tracked files unchanged",
)
