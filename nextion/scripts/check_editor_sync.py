#!/usr/bin/env python3
"""Fail closed when an Editor HMI change outruns its versioned nxwright sources.

Git provenance guard (not a proof of byte-for-byte equivalence). Read-only.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import sys

MODELS = ("NX4832K035_011", "NX8048P050_011")
VERSION = "7.0.0"


def git(root: Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(root), *args], text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if p.returncode:
        raise RuntimeError(f"git {' '.join(args)} failed: {p.stderr.strip()}")
    return p.stdout.strip()


def latest(root: Path, path: str) -> str:
    return git(root, "log", "-1", "--format=%H", "HEAD", "--", path)


def _trusted_generated_hmi(root: Path, hmi: str, revision: str) -> bool:
    """Identify a machine-published matching HMI+TFT pair, not Editor changes."""
    subject = git(root, "log", "-1", "--format=%s", revision)
    author = git(root, "log", "-1", "--format=%ae", revision)
    if author != "41898282+github-actions[bot]@users.noreply.github.com":
        return False
    if not subject.endswith("[skip ci]") or not subject.startswith((
        "build(nextion): publish", "test(nextion): compile"
    )):
        return False
    files = set(git(root, "show", "--format=", "--name-only", revision).splitlines())
    tft = hmi[:-4] + ".tft"
    return hmi in files and tft in files


def ensure(root: Path) -> None:
    git(root, "rev-parse", "--show-toplevel")
    for model in MODELS:
        source = f"nextion/tests/{model}/{VERSION}/source"
        hmi = f"nextion/releases/{VERSION}/FlowIO_Nextion_{model}-{VERSION}.HMI"
        if not (root / source / "app.toml").is_file():
            raise RuntimeError(f"missing nxwright source: {source}")
        if not (root / hmi).is_file():
            raise RuntimeError(f"missing tracked HMI: {hmi}")
        tracked = git(root, "ls-files", "--", hmi)
        if hmi not in tracked.splitlines():
            raise RuntimeError(f"HMI is not tracked by Git: {hmi}")
        dirty = git(root, "status", "--porcelain", "--untracked-files=no", "--", hmi)
        if dirty:
            raise RuntimeError(f"Editor HMI has uncommitted changes: {hmi}. "
                               "Save/commit or reconcile before building")
        hmi_rev, source_rev = latest(root, hmi), latest(root, source)
        if not hmi_rev or not source_rev:
            raise RuntimeError(f"Missing Git provenance for {hmi} or {source}")
        if hmi_rev != source_rev:
            p = subprocess.run(["git", "-C", str(root), "merge-base", "--is-ancestor",
                                source_rev, hmi_rev], stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE)
            if p.returncode == 0:
                if _trusted_generated_hmi(root, hmi, hmi_rev):
                    print(f"[NEXTION sync] verified CI-generated HMI/TFT release: {hmi}")
                    continue
                raise RuntimeError(
                    f"Editor HMI is newer than its nxwright sources: {hmi}\n"
                    f"  HMI revision: {hmi_rev[:12]}\n"
                    f"  Sources revision: {source_rev[:12]}\n"
                    "Extract this HMI into a temporary directory with pinned nxwright, "
                    "review the diff and reconcile before rebuilding. No auto-overwrite.")
            if p.returncode != 1:
                raise RuntimeError(f"Cannot compare Git provenance for {model}")
        print(f"[NEXTION sync] {model}: no newer tracked Editor HMI (provenance OK)")
    print("[NEXTION sync] Note: provenance check does not prove HMI and text equivalence")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    args = parser.parse_args()
    try:
        ensure(args.root.resolve())
    except (OSError, RuntimeError) as exc:
        print(f"[NEXTION sync] BLOCKED: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
