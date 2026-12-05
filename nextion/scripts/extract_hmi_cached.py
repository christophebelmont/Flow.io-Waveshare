"""Extract the current master, reusing only a verified complete extraction."""
import argparse
import hashlib
import json
import shutil
import subprocess
from pathlib import Path
from hmi_build_cache import fingerprint, cache_hit, record_success, digest

def extract(master, destination, nxwright, version, record):
    master = Path(master).resolve()
    destination = Path(destination).resolve()
    record = Path(record).resolve()
    nxwright = Path(nxwright).resolve()
    if destination.exists() or destination.is_symlink():
        raise ValueError("Destination must not exist")
    cache = record.parent / (record.name + ".source")
    if cache == destination or cache in destination.parents or destination in cache.parents:
        raise ValueError("Cache and destination must be separate")
    if master.is_relative_to(cache) or record.is_relative_to(cache):
        raise ValueError("Unsafe cache path")
    root = Path(master.anchor)
    key = fingerprint(root, [master, nxwright, Path(__file__), Path(__file__).with_name("hmi_build_cache.py")],
                      {"NXWright": version}, "extract", master.name)
    def outputs():
        return sorted(p for p in cache.rglob("*") if p.is_file())
    before = digest(master)
    hit = cache.is_dir() and cache_hit(root, record, key, outputs())
    if hit:
        try:
            subprocess.run([str(nxwright), "check", str(cache)], check=True)
        except subprocess.CalledProcessError:
            hit = False
    if not hit:
        if cache.exists():
            shutil.rmtree(cache)
        record.unlink(missing_ok=True)
        cache.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(nxwright), "extract", str(master), str(cache)], check=True)
        subprocess.run([str(nxwright), "check", str(cache)], check=True)
        if digest(master) != before:
            raise RuntimeError("Master changed during extraction")
        record_success(root, record, key, outputs())
    shutil.copytree(cache, destination)
    if digest(master) != before:
        raise RuntimeError("Master changed during cache reuse")
    print("NXWright extraction: " + ("CACHE HIT" if hit else "REBUILT"))

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("master", type=Path)
    p.add_argument("destination", type=Path)
    p.add_argument("--nxwright", required=True, type=Path)
    p.add_argument("--version", required=True)
    p.add_argument("--record", required=True, type=Path)
    a = p.parse_args()
    extract(a.master, a.destination, a.nxwright, a.version, a.record)
