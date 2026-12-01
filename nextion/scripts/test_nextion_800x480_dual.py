#!/usr/bin/env python3
"""Read-only preflight for a future shared 800x480 Nextion HMI pipeline."""
from __future__ import annotations

import importlib.util
from pathlib import Path
import struct
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "nextion/scripts/build_nextion_800x480.py"
spec = importlib.util.spec_from_file_location("build_nextion_800x480", SCRIPT)
assert spec and spec.loader
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

assert tuple(mod.MODELS) == ("NX8048P050_011", "NX8048P070_011")
assert mod.CANONICAL == "NX8048P050_011"
assert mod.WIDTH == 800 and mod.HEIGHT == 480
assert mod.MAX_OTA_BYTES == 6 * 1024 * 1024
assert len(set(v[1] for v in mod.MODELS.values())) == 2

plan = mod.plan("7.0.0")
for name in (
    "FlowIO_Nextion_NX8048P050_011-7.0.0.HMI",
    "FlowIO_Nextion_NX8048P050_011-7.0.0.tft",
    "FlowIO_Nextion_NX8048P070_011-7.0.0.tft",
):
    assert name in plan, name
assert "No automatic publish to binary/, releases/" in plan
small_runner = (ROOT / "nextion/scripts/run_nextion.py").read_text(encoding="utf-8")
assert 'MODEL = "NX4832K035_011"' in small_runner, "3.5-inch runner model changed"
# HMI-master mode orchestrates all three TFTs from two official HMIs.
# The historical ban on a shared runner was specific to source-first builds.
assert "hmi_reference.compile_from_hmi" in small_runner, (
    "default Nextion build must route through the authoritative HMI"
)
hmi_runner = (ROOT / "nextion/scripts/hmi_reference.py").read_text(encoding="utf-8")
assert "build_nextion_800x480.py" in hmi_runner, (
    "HMI-master orchestrator must compile both 800x480 model targets"
)
assert "tracking.hmi_path" in hmi_runner, (
    "official HMI must be selected by the orchestrator"
)

# Historical 6.0.0 is a ground-truth, same-source, distinct-device precedent.
release = ROOT / "nextion/releases/6.0.0"
legacy_hmi = release / mod.hmi_name("6.0.0")
assert legacy_hmi.is_file() and legacy_hmi.stat().st_size > 1000000
assert not (release / "FlowIO_Nextion_NX8048P070_011-6.0.0.HMI").exists(), (
    "5/7 must share ONE editable HMI"
)
legacy = []
for model in mod.MODELS:
    f = release / mod.tft_name(model, "6.0.0")
    result = mod.validate_tft(f, model)
    assert result["model"] == model
    assert result["device_id"] == mod.MODELS[model][1].hex()
    legacy.append(result)
assert legacy[0]["sha256"] != legacy[1]["sha256"], (
    "historical 5 and 7 inch TFT files must not be byte-identical"
)

# Negative checks: never trust filenames alone to label the target.
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "FlowIO_Nextion_NX8048P070_011-test.tft"
    data = bytearray(4096)
    struct.pack_into("<HH", data, 0x0c, 800, 480)
    data[0x2e:0x32] = mod.MODELS["NX8048P050_011"][1]
    path.write_bytes(data)
    assert mod.validate_tft(path, "NX8048P050_011")["size"] == 4096
    try:
        mod.validate_tft(path, "NX8048P070_011")
    except ValueError as exc:
        assert "renaming a TFT does not change its target" in str(exc)
    else:
        raise AssertionError("incorrect model was accepted")
    data[0x2e:0x32] = mod.MODELS["NX8048P070_011"][1]
    struct.pack_into("<HH", data, 0x0c, 480, 320)
    path.write_bytes(data)
    try:
        mod.validate_tft(path, "NX8048P070_011")
    except ValueError as exc:
        assert "embedded resolution" in str(exc)
    else:
        raise AssertionError("wrong resolution was accepted")
    # Minimal source contract; compilation is intentionally NOT performed.
    source = Path(tmp) / "shared"
    source.mkdir()
    (source / "app.toml").write_text(
        'screen = "NX8048P050"\nrotation = 0\npages = ["pageHome"]\n',
        encoding="utf-8",
    )
    assert mod.screen_of(source) == "NX8048P050"
    (source / "app.toml").write_text(
        'screen = "NX4832K035"\nrotation = 90\npages = ["pageHome"]\n',
        encoding="utf-8",
    )
    try:
        mod.screen_of(source)
    except ValueError as exc:
        assert "NX8048P050/P070" in str(exc)
    else:
        raise AssertionError("3.5-inch source accepted as 800x480")

# Ensure existing OTA/export contracts already preserve exact model identity.
export = (ROOT / "scripts/export_binaries.py").read_text(encoding="utf-8")
assert "display_compatibility" in export
assert "seen_nextion = set()" in export
assert "doublon Nextion dans le manifest" in export
firmware = (ROOT / "src/Modules/Network/FirmwareUpdateModule/"
            "FirmwareUpdateModule.cpp").read_text(encoding="utf-8")
assert "selected nextion artifact is incompatible with detected display" in firmware
assert "manifest contains duplicate nextion artifact" in firmware
print("PASS: one 800x480 HMI / two distinct model-specific TFT artifacts")
print("PASS: 6.0.0 archived 5/7 TFT headers and model separation")
print("PASS: model mismatch, resolution and accidental 3.5-inch source rejected")
print("PASS: no release/manifest modification; existing ESP32 OTA selector reused")
