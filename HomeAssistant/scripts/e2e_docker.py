#!/usr/bin/env python3
"""Lance les tests e2e Playwright dans l'image Docker officielle (navigateurs inclus).

Utilisation : pio run -e homeassistant -t e2e
Les captures README (docs/*.png) dépendent du rendu : elles doivent être produites dans cette image Docker.
Pour les régénérer : FLOWIO_HA_UPDATE_SNAPSHOTS=1 pio run -e homeassistant -t e2e (réécrit HomeAssistant/docs/).
Le compte rendu complet est écrit dans HomeAssistant/playwright.txt (non versionné).
Le dossier du projet est copié dans le conteneur (sans node_modules ni dist) : rien n'est installé sur l'hôte.
"""
from pathlib import Path
import json
import os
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
    update = os.environ.get("FLOWIO_HA_UPDATE_SNAPSHOTS") == "1"
    inside = (
        "mkdir /work && cd /src && "
        "tar cf - --exclude=node_modules --exclude=dist --exclude=test-results --exclude=playwright-report --exclude=playwright.txt . "
        "| tar xf - -C /work && cd /work && npm ci --no-audit --no-fund && npm run build && "
        f"npx playwright test --reporter=line{' --update-snapshots' if update else ''} > /src/playwright.txt 2>&1; "
        "code=$?; " + ("cp -r /work/docs/. /src/docs/; " if update else "") + "tail -n 5 /src/playwright.txt; exit $code"
    )
    print(f"Tests e2e dans {image} — compte rendu : {ROOT / 'playwright.txt'}", flush=True)
    return subprocess.run(["docker", "run", "--rm", "--ipc=host", "-v", f"{ROOT}:/src", image, "sh", "-c", inside]).returncode


if __name__ == "__main__":
    sys.exit(main())
