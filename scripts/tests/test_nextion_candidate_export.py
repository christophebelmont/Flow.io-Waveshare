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
# Even a fully cached pio run must repair stale binary/ when test candidates
# are enabled; post-build hooks alone are not invoked on a SCons cache hit.
exporter_source = (ROOT / "scripts/export_binaries.py").read_text(encoding="utf-8")
assert "Reconcile the small OTA catalogue at construction time too" in exporter_source
# SCons has neither env nor __file__ available before Import("env").
# This static assertion catches the two real CI failures from this refactor.
assert exporter_source.index('Import("env")') < exporter_source.index(
    'Path(env.subst("$PROJECT_DIR")) / "nextion" / "scripts"')
assert "Path(__file__)" not in exporter_source
sys.path.insert(0, str(ROOT / "nextion" / "scripts"))
from nextion_tft_selection import active_candidate_sources, CANDIDATE_DIR, DEVICE_IDS

VERSION = "7.0.0"
RELEASE_DIR = ROOT / "nextion" / "releases" / VERSION
CANDIDATE = ROOT / CANDIDATE_DIR
MODELS = ("NX4832K035_011", *DEVICE_IDS)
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
        assert sha(actual) == sha(expected), f"stale Origin/different TFT: {model}"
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

    with tempfile.TemporaryDirectory(prefix="flowio-dual-home-export-") as directory:
        root = Path(directory)
        release = root / "nextion/releases" / VERSION
        candidate = root / CANDIDATE_DIR
        binary = root / "binary"
        release.mkdir(parents=True)
        candidate.mkdir(parents=True)
        binary.mkdir()
        for model in MODELS:
            shutil.copyfile(RELEASE_DIR / NAMES[model], release / NAMES[model])
        for file in CANDIDATE.iterdir():
            if file.suffix in (".tft", ".HMI", ".json"):
                shutil.copyfile(file, candidate / file.name)
        assert set(active_candidate_sources(root, VERSION)) == set(DEVICE_IDS)

        env = FakeEnv()
        exported = runpy.run_path(
            str(ROOT / "scripts/export_binaries.py"),
            init_globals={"Import": lambda _name: None, "env": env},
        )
        fn = exported["_export_nextion_release"]
        g = fn.__globals__
        g["_project_dir"] = lambda: root
        g["_binary_dir"] = lambda: binary
        expected = {model: candidate / NAMES[model] for model in DEVICE_IDS}

        # 1. Old release files pre-existing in binary are forcibly upgraded.
        for model in MODELS:
            shutil.copyfile(release / NAMES[model], binary / NAMES[model])
        fn()
        assert_catalog(root, expected)
        first_manifest = (binary / "manifest.json").read_bytes()

        # 2. A second identical build preserves SHA/date/manifest bytes.
        fn()
        assert_catalog(root, expected)
        assert first_manifest == (binary / "manifest.json").read_bytes()

        # 3. A later old 5/7 export is repaired by the next firmware build.
        for model in DEVICE_IDS:
            shutil.copyfile(release / NAMES[model], binary / NAMES[model])
            assert sha(binary / NAMES[model]) != sha(expected[model])
        fn()
        assert_catalog(root, expected)

        # 4. A missing candidate is fatal, not an implicit Origin fallback.
        old_manifest = (binary / "manifest.json").read_bytes()
        model = "NX8048P070_011"
        missing = candidate / NAMES[model]
        saved = missing.read_bytes()
        missing.unlink()
        try:
            try:
                fn()
                raise AssertionError("missing candidate silently accepted")
            except RuntimeError as err:
                assert "missing/invalid" in str(err), err
            assert (binary / "manifest.json").read_bytes() == old_manifest
            for m in DEVICE_IDS:
                assert sha(binary / NAMES[m]) == sha(CANDIDATE / NAMES[m]), (
                    "failed candidate export modified binary/", m)
        finally:
            missing.write_bytes(saved)

        # 5. Both corrupted content and renamed/wrong hardware are rejected.
        model = "NX8048P050_011"
        target = candidate / NAMES[model]
        baseline = target.read_bytes()
        try:
            broken = bytearray(baseline)
            broken[0x2e:0x32] = DEVICE_IDS["NX8048P070_011"]
            target.write_bytes(broken)
            try:
                fn()
                raise AssertionError("wrong hardware ID silently accepted")
            except RuntimeError as err:
                assert "wrong hardware target" in str(err), err
            target.write_bytes(baseline[:-1] + bytes([baseline[-1] ^ 1]))
            try:
                fn()
                raise AssertionError("corrupted candidate silently accepted")
            except RuntimeError as err:
                assert "SHA-256 mismatch" in str(err), err
        finally:
            target.write_bytes(baseline)
        assert_catalog(root, expected)

        # 6. Opt-out is explicit: removing ACTIVE.json selects old Origin.
        (candidate / "ACTIVE.json").unlink()
        fn()
        assert_catalog(root, {})
        assert sha(binary / NAMES["NX4832K035_011"]) == sha(release / NAMES["NX4832K035_011"])
        print("PASS: stale legacy TFT replaced; unchanged manifest; missing/corrupt/wrong-ID "
              "fail closed; 3.5-inch preserved; explicit Origin opt-out")


if __name__ == "__main__":
    if "--check-live" in sys.argv:
        sources = active_candidate_sources(ROOT, VERSION)
        assert set(sources) == set(DEVICE_IDS), "feature branch ACTIVE.json missing"
        assert_catalog(ROOT, sources)
        for model in MODELS:
            entry = ROOT / "nextion/releases" / VERSION / NAMES[model]
            assert entry.is_file()
        print("PASS: live binary/ and local-release manifest use the SHA-pinned "
              "5/7-inch dual-Home TFTs; official 3.5-inch intact")
    else:
        isolated_simulations()
