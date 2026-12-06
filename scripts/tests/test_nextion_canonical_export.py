#!/usr/bin/env python3
"""Exercise TFT source selection and OTA catalogue through repeated exports.

Tests use an isolated scratch project, not the user's real binary/ or releases.
--check-live validates the current checkout after actual PlatformIO commands.
"""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import runpy
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# Even a fully cached pio run must repair stale binary/ when canonical TFTs
# have changed; post-build hooks alone are not invoked on a SCons cache hit.
exporter_source = (ROOT / "scripts/export_binaries.py").read_text(encoding="utf-8")
assert "Reconcile the small OTA catalogue at construction time too" in exporter_source
# SCons has neither env nor __file__ available before Import("env").
# This static assertion catches the two real CI failures from this refactor.
assert exporter_source.index('Import("env")') < exporter_source.index(
    'Path(env.subst("$PROJECT_DIR")) / "nextion" / "scripts"')
assert "Path(__file__)" not in exporter_source
sys.path.insert(0, str(ROOT / "nextion" / "scripts"))
from nextion_tft_selection import release_sources, DEVICE_IDS

VERSION = "7.0.0"
RELEASE_DIR = ROOT / "nextion" / "releases" / VERSION
MODELS = tuple(DEVICE_IDS)
NAMES = {model: f"FlowIO_Nextion_{model}-{VERSION}.tft" for model in MODELS}


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def assert_catalog(root: Path, expected_large: dict[str, Path]) -> None:
    binary = root / "binary"
    manifest = json.loads((binary / "manifest.json").read_text())
    assert manifest["schema"] == "flowio.firmware-manifest.v2"
    assert (root / ".pio/local-release/manifest.json").read_bytes() == (
        binary / "manifest.json").read_bytes(), "live manifest mirror mismatch"
    entries = [e for e in manifest["artifacts"]["nextion"] if e["version"] == VERSION]
    assert len(entries) == 3, f"expected three target TFTs: {entries}"
    assert {e["display_compatibility"] for e in entries} == set(MODELS)
    for model in MODELS:
        expected = expected_large.get(model, root / "nextion/releases" / VERSION / NAMES[model])
        actual = binary / NAMES[model]
        entry = next(e for e in entries if e["display_compatibility"] == model)
        assert actual.is_file(), actual
        assert sha(actual) == sha(expected), f"stale/different TFT: {model}"
        assert entry["sha256"] == sha(actual), f"manifest SHA differs: {model}"
        assert entry["size"] == actual.stat().st_size, f"manifest size differs: {model}"
        assert entry["path"] == NAMES[model] and entry["route"] == "/fwupdate/nextion"
        assert entry["target"] == "nextion" and entry["kind"] == "nextion-tft"


def isolated_simulations() -> None:
    class FakeEnv(dict):
        def __init__(self) -> None:
            super().__init__(CPPDEFINES=[("TFT_FIRMW", f'"{VERSION}"')])
        def get(self, key, default=None):
            return super().get(key, default)
        def GetProjectOption(self, _key):
            raise KeyError(_key)
        def AddPostAction(self, *args, **kwargs):
            pass
        def Depends(self, *args, **kwargs):
            pass
        def DataToBin(self, *args, **kwargs):
            return "spiffs.bin"
        def Value(self, value):
            return value
        def subst(self, value):
            return {"$PROJECT_DIR": str(root), "$PIOENV": "test"}.get(value, value)

    with tempfile.TemporaryDirectory(prefix="flowio-canonical-export-") as directory:
        root = Path(directory)
        release = root / "nextion/releases" / VERSION
        binary = root / "binary"
        release.mkdir(parents=True)
        binary.mkdir()
        for model in MODELS:
            shutil.copyfile(RELEASE_DIR / NAMES[model], release / NAMES[model])
        shutil.copyfile(ROOT / "nextion/ota-published-manifest.json", root / "nextion/ota-published-manifest.json")
        expected = release_sources(root, VERSION, verify_manifest=True)
        env = FakeEnv()
        exported = runpy.run_path(str(ROOT / "scripts/export_binaries.py"),
                                  init_globals={"Import": lambda _name: None, "env": env})
        fn = exported["_export_nextion_release"]
        # Stale files are replaced; the manifest stays stable on repeat.
        for model in MODELS:
            (binary / NAMES[model]).write_bytes(b"old")
        fn()
        assert_catalog(root, expected)
        first = (binary / "manifest.json").read_bytes()
        fn()
        assert (binary / "manifest.json").read_bytes() == first
        for model in MODELS:
            target = expected[model]
            initial = target.read_bytes()
            try:
                target.write_bytes(initial[:-1] + bytes([initial[-1] ^ 1]))
                try:
                    release_sources(root, VERSION, verify_manifest=True)
                    raise AssertionError("TFT SHA mismatch accepted")
                except RuntimeError:
                    pass
                bad = bytearray(initial)
                bad[0x2e] ^= 1
                target.write_bytes(bad)
                try:
                    fn()
                    raise AssertionError("TFT hardware mismatch accepted")
                except RuntimeError:
                    pass
                assert (binary / "manifest.json").read_bytes() == first
            finally:
                target.write_bytes(initial)
        print("PASS: canonical 3.5/5/7 release, stale export repaired, SHA and hardware checked")


if __name__ == "__main__":
    if "--check-live" in sys.argv:
        sources = release_sources(ROOT, VERSION, verify_manifest=True)
        assert_catalog(ROOT, sources)
        print("PASS: live manifest matches all canonical TFTs")
    else:
        isolated_simulations()
