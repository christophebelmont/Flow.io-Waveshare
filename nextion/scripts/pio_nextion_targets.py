"""PlatformIO entry point for the Nextion 7.0.0 three-model dev test release.

Registered only by [env:nextion]. Neither target builds ESP32/SPIFFS.
The default target extracts the OFFICIAL Editor HMI, validates a lossless
nxwright roundtrip and compiles the three native TFTs without overwriting
HMI artwork. 'manifest' only exports verified outputs or tracked releases.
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
        result = subprocess.run(
            [sys.executable, str(runner), mode],
            cwd=str(project_dir),
            check=False,
        )
        if result.returncode:
            print(f"[NEXTION ÉCHEC] mode={mode}. Le message [NEXTION ÉCHEC] "
                  "ci-dessus donne la cause et l'action à effectuer. "
                  "Une validation locale peut avoir réussi sans que GitHub "
                  "ait accepté le push.", flush=True)
        return result.returncode
    return action


env.AddCustomTarget(
    name="nextion",
    dependencies=None,
    actions=_invoke("compile"),
    title="Nextion HMI + TFT",
    description="Compile 3 TFTs from official HMI, then auto-commit and push validated Nextion files to GitHub",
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
    description="Re-extract official HMI, synchronize derived nxwright and compile all 3 TFTs",
)

env.AddCustomTarget(
    name="force",
    dependencies=None,
    actions=_invoke("force"),
    title="Nextion force",
    description="Force recompile 3 native TFTs from the two official HMI projects",
)
