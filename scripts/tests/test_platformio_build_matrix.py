#!/usr/bin/env python3
"""Regression gate for the three independent PlatformIO environments.

This checks the build configuration (not a substitute for compiling the images).
The CI compiles both ESP32 targets and runs the native Nextion manifest target.
"""
from pathlib import Path
import configparser
import re

ROOT = Path(__file__).resolve().parents[2]
parser = configparser.ConfigParser(interpolation=None, strict=True)
parser.read(ROOT / "platformio.ini", encoding="utf-8")

expected = ["Flowio-waveshare-esp32-s3", "nextion", "NextionRemoteDisplay"]
actual = parser.get("platformio", "default_envs").replace(",", " ").split()
assert actual == expected[:1], f"Bare pio run must build only Waveshare firmware: {actual}"
for name in [*expected, "all"]:
    assert parser.has_section(f"env:{name}"), f"missing {name}"

s3 = parser["env:Flowio-waveshare-esp32-s3"]
nextion = parser["env:nextion"]
remote = parser["env:NextionRemoteDisplay"]
aggregate = parser["env:all"]

assert aggregate.get("platform") == "native", "all must not build a fourth MCU image"
assert aggregate.get("targets").replace(",", " ").split() == ["build_all"], "missing combined default target"
assert "post:scripts/pio_all_targets.py" in aggregate.get("extra_scripts"), "missing all-environment build orchestrator"
assert s3.get("targets").replace(",", " ").split() == ["buildprog"], "S3 must not build Nextion"
assert nextion.get("targets").replace(",", " ").split() == ["nextion"], "native Nextion target missing"
assert nextion.get("platform") == "native"
assert "pio_nextion_targets.py" in nextion.get("extra_scripts")
assert "targets" not in remote, "RemoteDisplay must use normal ESP32 firmware target"
assert s3.get("platform") == remote.get("platform"), "ESP32 platform mismatch can downgrade Core"

exporter = (ROOT / "scripts/export_binaries.py").read_text(encoding="utf-8")
nextion_targets = (ROOT / "nextion/scripts/pio_nextion_targets.py").read_text(encoding="utf-8")
assert "_compile_nextion_for_firmware" not in exporter, "nested Nextion compile still registered"
assert not re.search(r'AddCustomTarget\s*\(\s*name\s*=\s*["\']nextion["\']', exporter)
assert "name=\"nextion\"" in nextion_targets, "native env missing Nextion target"
assert "name=\"manifest\"" in nextion_targets, "native env missing manifest-only target"
assert "env.DataToBin" in exporter, "paired firmware+SPIFFS export was removed"
assert "_assert_complete_release" in exporter, "paired OTA verification was removed"
assert "post:NextionRemoteDisplay/scripts/export_remote_binary.py" in remote.get("extra_scripts")
assert "_export_nextion_release(manifest_destination=_local_manifest_path())" in exporter, "Flow.io-only build must export the verified three-model TFT release"
assert "--local-only" in (ROOT / "nextion/scripts/run_nextion.py").read_text(encoding="utf-8")
assert "manifest_path=local_catalog" in (ROOT / "NextionRemoteDisplay/scripts/export_remote_binary.py").read_text(encoding="utf-8")
assert '"--scope", "all", "--local"' in (ROOT / "scripts/pio_all_targets.py").read_text(encoding="utf-8")
assert "verify_remote_manifest(root)" in (ROOT / "NextionRemoteDisplay/scripts/export_remote_binary.py").read_text(encoding="utf-8")
print("PASS: bare pio run selects Waveshare; -e all explicitly builds the three independent environments")
print("PASS: S3 only firmware+SPIFFS, Nextion only TFT/manifest, RemoteDisplay only ESP32")
print("PASS: S3/ESP32 shared toolchain and paired OTA/isolated remote export preserved")
