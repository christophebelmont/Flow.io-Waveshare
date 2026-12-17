"""Independent PlatformIO entry points for the Home Assistant frontend."""
from pathlib import Path
import subprocess
import sys

Import("env")

ROOT = Path(env.subst("$PROJECT_DIR")).resolve()
SCRIPT = ROOT / "HomeAssistant" / "scripts" / "build.py"


def run_mode(mode):
    def action(source, target, env):
        subprocess.run([sys.executable, str(SCRIPT), mode], cwd=str(ROOT), check=True)
    return action


def run_e2e(source, target, env):
    subprocess.run([sys.executable, str(ROOT / "HomeAssistant" / "scripts" / "e2e_docker.py")], cwd=str(ROOT), check=True)


env.AddCustomTarget(
    name="e2e",
    dependencies=None,
    actions=run_e2e,
    title="E2E Playwright (Docker)",
    description="Run Home Assistant Playwright tests in the official Playwright Docker image (report: HomeAssistant/playwright.txt)",
)

for name, mode, title in (
    ("homeassistant", "build", "Build Home Assistant cards"),
    ("check", "check", "Check Home Assistant TypeScript"),
    ("test", "test", "Test Home Assistant cards"),
    ("audit", "audit", "Audit Home Assistant npm dependencies"),
    ("package", "package", "Prepare Home Assistant Marketplace package"),
    ("release", "release", "Publish GitHub release v<version>.<N> (N auto; FLOWIO_HA_DRAFT=1 for a draft)"),
):
    env.AddCustomTarget(
        name=name,
        dependencies=None,
        actions=run_mode(mode),
        title=title,
        description=title + " (no firmware build)",
    )
