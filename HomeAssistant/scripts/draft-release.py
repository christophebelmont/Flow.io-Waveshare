"""Create a release from a validated HA package; never replace an existing release.

A beta is published directly (set FLOWIO_HA_DRAFT=1 to keep it as a draft); a stable release stays a draft."""
import hashlib
import json
import os
import re
from pathlib import Path
import subprocess
import sys
from check_version import check_version

ROOT = Path(__file__).resolve().parents[1]
FILES = ("flowio-home-assistant-cards.js", "release-metadata.json",
         "THIRD_PARTY_NOTICES.txt", "LICENSE", "package-lock.json",
         "RELEASE_NOTES.md", "SHA256SUMS")

def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()

def main():
    if len(sys.argv) != 3:
        raise SystemExit("Usage: draft-release.py PACKAGE_DIRECTORY TAG")
    package = Path(sys.argv[1]).resolve()
    tag = sys.argv[2]
    version = check_version()
    base = re.escape("v" + version)
    auto = tag == "v" + version + ".auto"
    # Test builds: v<version>.<N> (N incremented automatically) or the legacy v<version>-beta.<N>.
    beta = auto or bool(re.fullmatch(base + r"(\.|-beta\.)[1-9][0-9]*", tag))
    if not beta and tag not in (version, "v" + version):
        raise SystemExit("Tag must match the shared version")
    meta = json.loads((package / "release-metadata.json").read_text(encoding="utf-8"))
    commit = git("rev-parse", "HEAD")
    if meta["version"] != version or meta["commit"] != commit:
        raise SystemExit("Package must match the checked-out source commit and version")
    if git("status", "--porcelain", "--untracked-files=no"):
        raise SystemExit("Tracked source files must be clean")
    sums = {}
    for line in (package / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        digest, name = line.split(maxsplit=1)
        sums[name.strip()] = digest
    for name in FILES[:-1]:
        if hashlib.sha256((package / name).read_bytes()).hexdigest() != sums.get(name):
            raise SystemExit("Checksum mismatch: " + name)
    # Resolve the current checkout's repository via gh, never a hardcoded owner.
    origin = git("remote", "get-url", "origin")
    repo = subprocess.check_output(["gh", "repo", "view", origin, "--json", "nameWithOwner",
                                    "--jq", ".nameWithOwner"], cwd=ROOT, text=True).strip()
    # Query drafts too. Fail closed if GitHub cannot list releases.
    releases = json.loads(subprocess.check_output(
        ["gh", "api", "--paginate", "--slurp", "repos/" + repo + "/releases?per_page=100"],
        cwd=ROOT, text=True))
    if auto:
        # Next number = highest existing v<version>.<N> or v<version>-beta.<N> (releases, drafts and tags) + 1.
        numbered = re.compile(base + r"(?:\.|-beta\.)([1-9][0-9]*)$")
        names = [item["tag_name"] for page in releases for item in page]
        names += [ref.split("refs/tags/")[-1] for ref in git("ls-remote", "--tags", "origin").splitlines()]
        found = [int(m.group(1)) for name in names if (m := numbered.fullmatch(name))]
        tag = "v" + version + "." + str((max(found) if found else 0) + 1)
        print("Next test tag: " + tag)
    # Refuse existing tags; never attach to an older source commit.
    if git("ls-remote", "--tags", "origin", "refs/tags/" + tag):
        raise SystemExit("Tag already exists; use the existing release process instead")
    matches = [item for page in releases for item in page
               if item["tag_name"] == tag]
    if matches:
        raise SystemExit("A release or draft already exists. Refusing automatic replacement; review the existing draft first.")
    draft = not beta or os.environ.get("FLOWIO_HA_DRAFT") == "1"
    subprocess.run(["gh", "release", "create", tag, "--repo", repo,
                    "--target", commit, *(["--draft"] if draft else []), "--latest=false",
                    # Test tags remain normal releases for Marketplace compatibility.
                    "--title", "Flow.io " + tag.removeprefix("v"),
                    "--notes-file", str(package / "RELEASE_NOTES.md"),
                    *[str(package / name) for name in FILES]], cwd=ROOT, check=True)
    print("Release " + tag + (" created as a draft: publish it on GitHub." if draft else " published."))

if __name__ == "__main__":
    main()
