"""PlatformIO entry point for the Nextion 7.0.0 models.

Only [env:nextion] uses these targets; no ESP32/SPIFFS build occurs.
Two official Editor HMI projects (3.5-inch and shared 5/7-inch) are validated
against nxwright and yield three model-specific TFTs. The default target and
'sync' are equivalent. 'manifest' exports existing verified TFTs without
recompilation; 'force' rebuilds from the official HMI. Automatic GitHub
publication is skipped for read-only/offline clones.
"""
Import("env")

from pathlib import Path
import subprocess
import sys

project_dir = Path(env.subst("$PROJECT_DIR")).resolve()
runner = project_dir / "nextion" / "scripts" / "run_nextion.py"


def _invoke(mode, *, publish=True):
    def action(source, target, env):
        print(f"[NEXTION] mode={mode}; ESP32/SPIFFS build disabled")
        command = [sys.executable, str(runner), mode] if publish else [
            sys.executable, str(runner.with_name("hmi_reference.py")), mode, "--no-publish"
        ]
        result = subprocess.run(
            command,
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
    description="Validate two official HMI projects and build 3 model-specific TFTs; publish only when GitHub write access is available",
)
env.AddCustomTarget(
    name="manifest",
    dependencies=None,
    actions=_invoke("manifest"),
    title="Nextion manifest",
    description="Export existing verified TFTs and refresh binary/manifest.json without recompiling",
)

env.AddCustomTarget(
    name="sync",
    dependencies=None,
    actions=_invoke("sync"),
    title="Nextion sync",
    description="Compatibility alias: normal checked HMI/nxwright/TFT pipeline",
)

env.AddCustomTarget(
    name="force",
    dependencies=None,
    actions=_invoke("force"),
    title="Nextion force",
    description="Force recompile 3 native TFTs from the two official HMI projects",
)

env.AddCustomTarget(
    name="no-publish",
    dependencies=None,
    actions=_invoke("compile", publish=False),
    title="Nextion no-publish",
    description="Validate and compile HMI/TFT locally without Git commit or push",
)
