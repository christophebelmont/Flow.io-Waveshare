#!/usr/bin/env python3
"""Lance les tests e2e Playwright dans l'image Docker officielle (navigateurs inclus).

Utilisation : pio run -e homeassistant -t e2e
Le compte rendu complet est écrit dans HomeAssistant/playwright.txt (non versionné).
Le dossier du projet est copié dans le conteneur (sans node_modules ni dist) : rien n'est installé sur l'hôte.
"""
from pathlib import Path
import json
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def playwright_version():
    lock = json.loads((ROOT / "package-lock.json").read_text(encoding="utf-8"))
    return lock["packages"]["node_modules/@playwright/test"]["version"]


def main():
    if not shutil.which("docker"):
        print("Docker est introuvable : installer Docker pour lancer les tests e2e.", file=sys.stderr)
        return 1
    image = f"mcr.microsoft.com/playwright:v{playwright_version()}-noble"
    inside = (
        "mkdir /work && cd /src && "
        "tar cf - --exclude=node_modules --exclude=dist --exclude=test-results --exclude=playwright-report --exclude=playwright.txt . "
        "| tar xf - -C /work && cd /work && npm ci --no-audit --no-fund && npm run build && "
        "npx playwright test --reporter=line > /src/playwright.txt 2>&1; "
        "code=$?; tail -n 5 /src/playwright.txt; exit $code"
    )
    print(f"Tests e2e dans {image} — compte rendu : {ROOT / 'playwright.txt'}", flush=True)
    return subprocess.run(["docker", "run", "--rm", "--ipc=host", "-v", f"{ROOT}:/src", image, "sh", "-c", inside]).returncode


if __name__ == "__main__":
    sys.exit(main())
