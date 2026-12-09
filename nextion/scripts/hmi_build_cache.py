"""Content-addressed cache metadata; never grants visual or OTA approval."""
import hashlib
import json
import os
import tempfile
from pathlib import Path

def digest(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def inventory(root, paths):
    root = Path(root).resolve()
    result = {}
    for item in paths:
        path = (root / item).resolve()
        name = path.relative_to(root).as_posix()
        if not path.is_file():
            raise ValueError(f"Missing cache input/output: {name}")
        result[name] = digest(path)
    if not result:
        raise ValueError("Empty cache inventory")
    return result

def fingerprint(root, inputs, tools, stage, target):
    if not stage or not target or not tools or not all(isinstance(v, str) and v.strip() for v in tools.values()):
        raise ValueError("Missing stage, target or tool versions")
    payload = dict(schema=1, stage=stage, target=target,
                   tools=tools, inputs=inventory(root, inputs))
    return hashlib.sha256(json.dumps(payload, sort_keys=True, separators=(",", ":")).encode()).hexdigest()

def cache_hit(root, record, key, outputs):
    try:
        data = json.loads(Path(record).read_text(encoding="utf-8"))
        return data["schema"] == 1 and data["key"] == key and data["outputs"] == inventory(root, outputs)
    except (OSError, ValueError, KeyError, TypeError):
        return False

def record_success(root, record, key, outputs):
    """Call only after successful build and required stage checks."""
    data = dict(schema=1, key=key, outputs=inventory(root, outputs))
    record = Path(record)
    record.parent.mkdir(parents=True, exist_ok=True)
    fd, temp = tempfile.mkstemp(dir=record.parent, prefix=".cache-")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as stream:
            json.dump(data, stream, sort_keys=True)
        os.replace(temp, record)
    finally:
        if os.path.exists(temp):
            os.unlink(temp)
