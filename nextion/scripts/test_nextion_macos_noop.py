#!/usr/bin/env python3
"""Real macOS CI no-op regression: repeat the full Nextion target after a build.

Run only after `pio run -e nextion` has produced and validated all TFTs.
Tests a second invocation without any HMI/source changes. Unlike a mocked
macOS-style Git test, this executes on the hosted native macOS runner.
"""
from pathlib import Path
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def git(*args: str) -> str:
    result = subprocess.run(
        ["git", "-C", str(ROOT), *args],
        text=True, capture_output=True, check=True, timeout=30)
    return result.stdout.strip()


def main() -> None:
    if sys.platform != "darwin" or os.getenv("GITHUB_ACTIONS") != "true":
        raise RuntimeError("Run this test on a native GitHub Actions macOS runner")
    manifest = ROOT / "binary/manifest.json"
    if not manifest.is_file():
        raise AssertionError("The first macOS Nextion build did not produce a manifest")
    previous_manifest = manifest.read_bytes()
    previous_mtime = manifest.stat().st_mtime_ns
    previous_head = git("rev-parse", "HEAD")
    previous_status = git("status", "--porcelain", "--untracked-files=no")
    result = subprocess.run(
        ["pio", "run", "-e", "nextion"],
        cwd=ROOT, text=True, capture_output=True, check=False,
        timeout=300)
    log = result.stdout + "\n" + result.stderr
    print(log, flush=True)
    if result.returncode:
        raise AssertionError(f"Second Nextion compilation failed: {result.returncode}")
    required = (
        "No changes: validated HMI/TFT manifest, no compile needed.",
        "[NEXTION GitHub] CI : lecture seule",
    )
    for marker in required:
        if marker not in log:
            raise AssertionError(f"Missing no-op marker: {marker}")
    if manifest.read_bytes() != previous_manifest:
        raise AssertionError("A no-op Nextion build changed the OTA manifest")
    if manifest.stat().st_mtime_ns != previous_mtime:
        raise AssertionError("A no-op Nextion build rewrote the OTA manifest")
    if git("rev-parse", "HEAD") != previous_head:
        raise AssertionError("A CI Nextion run created a Git commit")
    if git("status", "--porcelain", "--untracked-files=no") != previous_status:
        raise AssertionError("A no-op Nextion run modified tracked files")
    print("[NEXTION macOS] Native second build validated: cache hit, unchanged manifest, no Git commit.")


if __name__ == "__main__":
    main()
