"""Hydrate ignored local OTA outputs from immutable, versioned release files.

Never replace a locally built artifact. The live catalogue is regenerated from
actual bytes by export_binaries (not copied from a potentially stale snapshot).
"""
from pathlib import Path
import hashlib
import json
import shutil


def _copy_missing(source: Path, destination: Path) -> None:
    if destination.exists():
        return
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_name(destination.name + '.seed-tmp')
    try:
        shutil.copyfile(source, temporary)
        temporary.replace(destination)
    finally:
        temporary.unlink(missing_ok=True)


def restore_published_ota(root: Path) -> None:
    published = root / 'ota' / 'published'
    for source in sorted((published / 'binary').glob('*')):
        if source.is_file():
            _copy_missing(source, root / 'binary' / source.name)

    remote = Path('NextionRemoteDisplay/binary')
    descriptor = published / remote / 'manifest.json'
    if not descriptor.is_file():
        return
    metadata = json.loads(descriptor.read_text(encoding='utf-8'))['firmware']
    name = metadata['file']
    if Path(name).name != name:
        raise ValueError('Invalid published RemoteDisplay filename')
    source = descriptor.parent / name
    if source.stat().st_size != metadata['size'] or hashlib.sha256(source.read_bytes()).hexdigest() != metadata['sha256']:
        raise ValueError('Published RemoteDisplay firmware SHA-256/size mismatch')
    local_descriptor = root / remote / 'manifest.json'
    if not local_descriptor.exists():
        # The descriptor is made visible only after both identical copies.
        local_firmware = root / remote / name
        shared_firmware = root / 'binary' / name
        for destination in (local_firmware, shared_firmware):
            if destination.exists() and hashlib.sha256(destination.read_bytes()).hexdigest() != metadata['sha256']:
                raise ValueError('Local RemoteDisplay firmware without matching descriptor; rebuild RemoteDisplay')
        _copy_missing(source, local_firmware)
        _copy_missing(source, shared_firmware)
        _copy_missing(descriptor, local_descriptor)


if __name__ == '__main__':
    restore_published_ota(Path(__file__).resolve().parents[1])
