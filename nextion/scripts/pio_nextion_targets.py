"""PlatformIO entry point for the Nextion 7.0.0 three-model dev test release.

Registered only by [env:nextion]. Neither target builds ESP32/SPIFFS.
The default target compiles NX4832K035 (3.5-inch); the manifest helper also
copies the separately nxwright-compiled 5-inch/7-inch TFT release assets to
binary/ and lists all three in binary/manifest.json. 'manifest' only copies.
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
    description="Compile 3.5in HMI/TFT; export 3.5in+5in+7in TFTs into binary/manifest.json",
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
