"""Export ESP32-only firmware into an independent RemoteDisplay release folder."""
from pathlib import Path
import hashlib
import json
import shutil
Import("env")

root = Path(env.subst("$PROJECT_DIR"))
destination = root / "NextionRemoteDisplay" / "binary"
raw_version = str(env.GetProjectOption("custom_version", "0.7.2"))
version = raw_version.strip("\\'\\\"")
if not version or not all(c.isalnum() or c in ".-_" for c in version):
    raise RuntimeError("Invalid RemoteDisplay version")

def export(source, target, _env):
    firmware = Path(str(source[0]))
    if not firmware.is_file():
        raise RuntimeError(f"RemoteDisplay binary missing: {firmware}")
    destination.mkdir(parents=True, exist_ok=True)
    name = f"FlowIO_RemoteDisplay_ESP32-{version}.bin"
    final = destination / name
    temporary = destination / (name + ".tmp")
    shutil.copyfile(firmware, temporary)
    temporary.replace(final)
    digest = hashlib.sha256(final.read_bytes()).hexdigest()
    manifest = {
        "schema": "flowio.remote-display.firmware.v1",
        "product": "Flow.io RemoteDisplay",
        "target": "esp32doit-devkit-v1",
        "version": version,
        "firmware": {"file": name, "size": final.stat().st_size, "sha256": digest},
    }
    manifest_path = destination / "manifest.json"
    temporary_manifest = destination / "manifest.json.tmp"
    temporary_manifest.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    temporary_manifest.replace(manifest_path)
    print(f"[RemoteDisplay] exported {final.relative_to(root)} (SHA-256 {digest})")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", export)
