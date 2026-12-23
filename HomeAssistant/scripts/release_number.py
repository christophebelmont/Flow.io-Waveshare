"""Allocate Home Assistant package numbers without changing the firmware version."""
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
# Output of every local build, ignored by Git and replaced at each build.
LOCAL_PACKAGE = "local"


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()


def remote_inventory():
    """Include drafts and standalone tags. Propagate lookup failures before publishing."""
    origin = git("remote", "get-url", "origin")
    repo = subprocess.check_output(["gh", "repo", "view", origin, "--json", "nameWithOwner",
                                    "--jq", ".nameWithOwner"], cwd=ROOT, text=True).strip()
    pages = json.loads(subprocess.check_output(
        ["gh", "api", "--paginate", "--slurp", "repos/" + repo + "/releases?per_page=100"],
        cwd=ROOT, text=True))
    tags = {item["tag_name"] for page in pages for item in page}
    for ref in git("ls-remote", "--tags", "--refs", "origin").splitlines():
        tags.add(ref.split("\t", 1)[1].removeprefix("refs/tags/"))
    return repo, tags


def local_packages():
    directory = ROOT / "binary"
    names = {path.name for path in directory.iterdir()} if directory.exists() else set()
    # Protect tracked packages even in a sparse checkout.
    for path in git("ls-files", "-z", "--", "binary/").split("\0"):
        if path:
            names.add(Path(path).parts[1])
    names.discard(LOCAL_PACKAGE)
    return names


def select_number(version, packages, tags, requested="auto"):
    prefix = re.escape(version)
    local = re.compile(prefix + r"\.([1-9][0-9]*)")
    remote = re.compile("v" + prefix + r"(?:\.|-beta\.)([1-9][0-9]*)")
    used = {int(match[1]) for pattern, names in ((local, packages), (remote, tags))
            for name in names if (match := pattern.fullmatch(name))}
    if requested == "auto":
        return max(used, default=0) + 1
    if not re.fullmatch(r"[1-9][0-9]*", requested):
        raise RuntimeError("FLOWIO_HA_RELEASE must be a positive integer")
    number = int(requested)
    if number in used:
        raise RuntimeError(f"Release number {version}.{number} is already in use locally or remotely")
    return number
