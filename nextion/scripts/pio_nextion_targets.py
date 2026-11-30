"""PlatformIO entry point for the Nextion 7.0.0 three-model dev test release.

Registered only by [env:nextion]. Neither target builds ESP32/SPIFFS.
The default target auto-syncs Nextion Editor HMI and nxwright sources, then
compiles both families with independent caches and exports all three native
TFTs. 'manifest' only exports verified outputs or tracked releases.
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
    description="Automatically sync Editor HMI and nxwright, verify both families and export three TFTs",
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
    description="Automatic bidirectional HMI/nxwright reconciliation and validated build",
)

env.AddCustomTarget(
    name="force",
    dependencies=None,
    actions=_invoke("force"),
    title="Nextion force",
    description="Rebuild all three models from nxwright sources without provenance or cache; tracked files unchanged",
)
