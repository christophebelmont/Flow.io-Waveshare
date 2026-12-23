#!/usr/bin/env python3
"""git pull --ff-only that lets committed files replace locally generated copies.

A pull refuses to overwrite untracked files. Under the generated-output folders
below, such a file is a build product: the committed version wins and the local
copy is removed. Any other blocking file stops the pull untouched.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GENERATED = ("HomeAssistant/binary/", "binary/", "NextionRemoteDisplay/binary/")


def pull(args):
    return subprocess.run(["git", "pull", "--ff-only", *args], cwd=ROOT, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)


def blocking(output):
    match = re.search(r"would be overwritten by (?:merge|checkout):\n(.*?)\nPlease", output, re.S)
    return [line.strip() for line in match.group(1).splitlines() if line.strip()] if match else []


def main(args):
    result = pull(args)
    print(result.stdout, end="")
    files = blocking(result.stdout)
    if result.returncode == 0 or not files:
        return result.returncode
    others = [f for f in files if not f.startswith(GENERATED)]
    if others:
        print("Pull stopped: these local files are not build outputs:\n  " + "\n  ".join(others))
        return 1
    for name in files:
        (ROOT / name).unlink()
        print("Replaced by the committed version: " + name)
    result = pull(args)
    print(result.stdout, end="")
    return result.returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
