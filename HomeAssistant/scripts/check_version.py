"""Verify the shared Flow.io / Home Assistant release version."""
import configparser
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]

def check_version():
    config = configparser.ConfigParser(interpolation=None)
    with (ROOT.parent / "platformio.ini").open(encoding="utf-8") as source:
        config.read_file(source)
    version = config["common"]["firmware_version"].strip().strip("'").strip('"')
    if not re.fullmatch(r"[0-9]{4}\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)", version):
        raise RuntimeError(f"Invalid Flow.io version: {version}")
    package = json.loads((ROOT / "package.json").read_text(encoding="utf-8"))
    lock = json.loads((ROOT / "package-lock.json").read_text(encoding="utf-8"))
    for name, actual in (
        ("package.json", package.get("version")),
        ("package-lock.json", lock.get("version")),
        ("package-lock.json root", lock.get("packages", {}).get("", {}).get("version")),
    ):
        if actual != version:
            raise RuntimeError(f"{name}: {actual!r} != Flow.io {version}")
    print(f"PASS: Flow.io / Home Assistant {version}", flush=True)
    return version

if __name__ == "__main__":
    check_version()
