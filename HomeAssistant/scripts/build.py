"""Build the frontend with a compatible Node runtime, without changing defaults."""
import hashlib
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import urllib.request
import json
import tarfile
import zipfile
import tempfile
from check_version import check_version

ROOT = Path(__file__).resolve().parents[1]
MAJOR = (ROOT / ".nvmrc").read_text().strip().lstrip("v")
# Keep manually managed tools separate from PlatformIO's package manager.
CORE_DIR = Path(os.environ.get("PLATFORMIO_CORE_DIR", str(Path.home() / ".platformio"))).expanduser()
CACHE = CORE_DIR / "cache" / "flowio" / "homeassistant-node"
LEGACY_CACHE = Path(os.environ.get("LOCALAPPDATA", str(Path.home() / ".cache")) if os.name == "nt" else os.environ.get("XDG_CACHE_HOME", str(Path.home() / ".cache"))) / "flowio" / "homeassistant-node"
WINDOWS = os.name == "nt"


def compatible(node):
    if not node:
        return False
    try:
        version = subprocess.check_output([str(node), "--version"], text=True).strip()
        return version.lstrip("v").split(".")[0] == MAJOR
    except (OSError, subprocess.CalledProcessError):
        return False


def runtime():
    executable = "node.exe" if WINDOWS else "node"
    current = shutil.which(executable)
    if compatible(current):
        return Path(current).resolve().parent
    nvm = Path(os.environ.get("NVM_DIR", str(Path.home() / ".nvm")))
    candidates = list(nvm.glob("versions/node/v" + MAJOR + ".*/bin/node"))
    if WINDOWS and os.environ.get("NVM_HOME"):
        candidates.extend(Path(os.environ["NVM_HOME"]).glob("v" + MAJOR + ".*/node.exe"))
    for node in sorted(candidates, reverse=True):
        if compatible(node):
            print(f"Reusing installed Node: {node}", flush=True)
            return node.parent
    for cache in (CACHE, LEGACY_CACHE, ROOT.parent / ".pio" / "homeassistant-node"):
        for node in sorted(cache.glob("*/" + ("node.exe" if WINDOWS else "bin/node")), reverse=True):
            if compatible(node):
                print(f"Reusing cached Node: {node}", flush=True)
                return node.parent
    system = {"Linux": "linux", "Darwin": "darwin", "Windows": "win"}.get(platform.system())
    arch = {"x86_64": "x64", "amd64": "x64", "aarch64": "arm64", "arm64": "arm64"}.get(platform.machine().lower())
    if not system or not arch:
        raise RuntimeError("Unsupported Node platform: " + platform.platform())
    base = "https://nodejs.org/dist/"
    with urllib.request.urlopen(base + "index.json", timeout=60) as response:
        releases = json.load(response)
    release = next(r for r in releases if r["version"].startswith("v" + MAJOR + ".") and r["lts"])
    version = release["version"]
    stem = f"node-{version}-{system}-{arch}"
    filename = stem + (".zip" if WINDOWS else ".tar.gz")
    CACHE.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=CACHE) as temporary:
        temp = Path(temporary)
        archive = temp / filename
        print(f"Downloading {filename} into {CACHE}", flush=True)
        with urllib.request.urlopen(base + version + "/" + filename, timeout=120) as response, archive.open("wb") as out:
            shutil.copyfileobj(response, out)
        with urllib.request.urlopen(base + version + "/SHASUMS256.txt", timeout=60) as response:
            sums = response.read().decode().splitlines()
        expected = next(line.split()[0] for line in sums if line.split()[-1] == filename)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != expected:
            raise RuntimeError("Node archive checksum mismatch")
        print("SHA-256 verified; extracting Node runtime", flush=True)
        if WINDOWS:
            with zipfile.ZipFile(archive) as z:
                z.extractall(temp)
        else:
            with tarfile.open(archive) as t:
                # Official Node archives contain internal links; reject escaping paths.
                for member in t.getmembers():
                    destination = (temp / member.name).resolve()
                    if not destination.is_relative_to(temp.resolve()):
                        raise RuntimeError("Unsafe archive path")
                    if member.issym() or member.islnk():
                        link = ((destination.parent if member.issym() else temp) / member.linkname).resolve()
                        if not link.is_relative_to(temp.resolve()):
                            raise RuntimeError("Unsafe archive link")
                if hasattr(tarfile, "data_filter"):
                    t.extractall(temp, filter="data")
                else:
                    t.extractall(temp)
        try:
            (temp / stem).rename(CACHE / stem)
        except OSError:
            # Another clone may have installed the same runtime concurrently.
            if not compatible(CACHE / stem / ("node.exe" if WINDOWS else "bin/node")):
                raise
    return CACHE / stem / ("" if WINDOWS else "bin")


def local_workspace():
    # Keep each checkout isolated, including branches in separate worktrees.
    identity = hashlib.sha256(os.path.normcase(str(ROOT)).encode()).hexdigest()[:24]
    workspace = CORE_DIR / "cache" / "flowio" / "homeassistant-build" / identity
    workspace.mkdir(parents=True, exist_ok=True)
    if workspace.resolve() == ROOT:
        raise RuntimeError("Build cache must be separate from source")
    excluded = {"node_modules", ".git", "dist", "binary", "playwright-report", "test-results", "__pycache__", ".DS_Store"}
    def sync(source, destination):
        destination.mkdir(parents=True, exist_ok=True)
        entries = {p.name: p for p in source.iterdir() if p.name not in excluded}
        for old in destination.iterdir():
            if old.name not in entries and old.name not in excluded:
                if old.is_dir() and not old.is_symlink():
                    shutil.rmtree(old)
                else:
                    old.unlink()
        for name, item in entries.items():
            target = destination / name
            if item.is_dir():
                if target.exists() and not target.is_dir():
                    target.unlink()
                sync(item, target)
            else:
                if target.is_dir():
                    shutil.rmtree(target)
                if not target.is_file() or item.read_bytes() != target.read_bytes():
                    shutil.copy2(item, target)
    print(f"Synchronizing sources to local workspace: {workspace}", flush=True)
    sync(ROOT, workspace)
    return workspace


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "build"
    if mode not in ("build", "check", "test", "audit", "package", "release", "beta"):
        raise SystemExit("Expected build, check, test, audit, package, release or beta")
    version = check_version()
    package = ROOT / "binary" / version
    publish_mode = mode if mode in ("release", "beta") else None
    if mode in ("build", "release", "beta"):
        mode = "package"
    if mode == "package":
        tracked = subprocess.check_output(["git", "ls-files", "--", "binary/" + version + "/"], cwd=ROOT, text=True).strip()
        if tracked:
            raise RuntimeError("Published package is tracked; refusing to overwrite it. Use a new version.")
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
        if subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, text=True).strip():
            raise RuntimeError("Tracked source files must be clean")
    workspace = local_workspace()
    directory = runtime()
    node = directory / ("node.exe" if WINDOWS else "node")
    env = dict(os.environ, PATH=str(directory) + os.pathsep + os.environ.get("PATH", ""))
    npm_cli = directory / ("node_modules/npm/bin/npm-cli.js" if WINDOWS else "../lib/node_modules/npm/bin/npm-cli.js")
    if not npm_cli.is_file():
        raise RuntimeError("npm not found in selected Node installation")
    npm = [str(node), str(npm_cli.resolve())]
    env["npm_config_cache"] = str(CORE_DIR / "cache" / "flowio" / "npm-cache")
    def run(*args, check=True):
        return subprocess.run([*npm, *args], cwd=workspace, env=env, check=check).returncode
    node_version = subprocess.check_output([str(node), "--version"], text=True).strip()
    npm_version = subprocess.check_output([*npm, "--version"], cwd=workspace, env=env, text=True).strip()
    print(f"Node {node_version}; npm {npm_version}", flush=True)
    digest = hashlib.sha256()
    for name in ("package.json", "package-lock.json"):
        digest.update((ROOT / name).read_bytes())
    digest.update((node_version + npm_version + platform.platform() + platform.machine()).encode())
    fingerprint = digest.hexdigest()
    stamp = workspace / "node_modules" / ".flowio-build-fingerprint"
    suffix = ".cmd" if WINDOWS else ""
    if not stamp.is_file() or stamp.read_text().strip() != fingerprint or not all(
        (workspace / "node_modules" / ".bin" / (name + suffix)).is_file()
        for name in ("vitest", "tsc", "esbuild")
    ):
        print("Installing npm dependencies on local disk...", flush=True)
        run("ci", "--no-audit", "--no-fund", "--prefer-offline")
        stamp.write_text(fingerprint + "\n")
    else:
        print("Reusing local npm dependencies", flush=True)
    if mode in ("build", "package"):
        print("Running unit tests and building bundle...", flush=True)
        run("test")
        run("run", "build")
        output = ROOT / "dist"
        output.mkdir(exist_ok=True)
        for name in ("flowio-home-assistant-cards.js", "metafile.json"):
            source = workspace / "dist" / name
            if not source.is_file():
                raise RuntimeError(f"Missing build output: {source}")
            target = output / name
            if not target.is_file() or source.read_bytes() != target.read_bytes():
                temporary = target.with_name(target.name + ".tmp")
                shutil.copy2(source, temporary)
                temporary.replace(target)
        print(f"Validated bundle available in {output}", flush=True)
        if mode == "package":
            env.update(RELEASE_VERSION=version, RELEASE_SOURCE_SHA=commit)
            env.pop("HA_SMOKE_TESTED", None)
            subprocess.run([str(node), "scripts/prepare-release.mjs"], cwd=workspace, env=env, check=True)
            names = ("flowio-home-assistant-cards.js", "release-metadata.json",
                     "THIRD_PARTY_NOTICES.txt", "LICENSE", "package-lock.json", "RELEASE_NOTES.md")
            if subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip() != commit or subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, text=True).strip():
                raise RuntimeError("Source changed during packaging")
            package.parent.mkdir(exist_ok=True)
            with tempfile.TemporaryDirectory(dir=package.parent) as temp:
                staging = Path(temp) / "marketplace"
                staging.mkdir()
                for name in names:
                    shutil.copy2(workspace / "dist" / name, staging / name)
                (staging / "SHA256SUMS").write_text("".join(
                    hashlib.sha256((staging / name).read_bytes()).hexdigest() + "  " + name + "\n"
                    for name in names), encoding="utf-8")
                if package.exists():
                    shutil.rmtree(package)
                staging.rename(package)
            print(f"Local and Marketplace package available in {package}", flush=True)
    elif mode == "check":
        run("run", "check")
    elif mode == "test":
        run("test")
    else:
        first = run("audit", check=False)
        second = run("audit", "--omit=dev", check=False)
        return first or second
    if publish_mode:
        tag = "v" + version
        if publish_mode == "beta":
            # Numéro incrémenté automatiquement (v<version>.<N>) ; FLOWIO_HA_BETA=<N> force un numéro.
            number = os.environ.get("FLOWIO_HA_BETA", "auto")
            if number != "auto" and (not number.isascii() or not number.isdecimal() or number.startswith("0")):
                raise RuntimeError("FLOWIO_HA_BETA must be a positive integer")
            tag += "." + number
        subprocess.run([sys.executable, str(ROOT / "scripts" / "draft-release.py"),
                        str(package), tag], cwd=ROOT, check=True)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit("Home Assistant build interrupted")
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        sys.exit(f"Home Assistant build failed: {error}")
