#!/usr/bin/env python3
"""Verify the opt-in aggregate PlatformIO target without compiling ESP32."""

from pathlib import Path
import configparser
import runpy
import subprocess
import sys
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
config = configparser.ConfigParser(interpolation=None)
assert config.read(ROOT / "platformio.ini", encoding="utf-8")
assert config.get("platformio", "default_envs").strip() == "Flowio-waveshare-esp32-s3"
assert config.get("env:all", "targets").strip() == "build_all"


class MockEnv:
    def __init__(self):
        self.target = None

    def subst(self, variable):
        assert variable == "$PROJECT_DIR"
        return str(ROOT)

    def AddCustomTarget(self, **kwargs):
        assert self.target is None
        self.target = kwargs


fake = MockEnv()
scope = runpy.run_path(
    str(ROOT / "scripts" / "pio_all_targets.py"),
    init_globals={"env": fake, "Import": lambda name: None},
)
assert fake.target["name"] == "build_all"
assert fake.target["dependencies"] is None
action = fake.target["actions"]

names = scope["BUILD_ENVS"]
assert names == (
    "Flowio-waveshare-esp32-s3",
    "NextionRemoteDisplay",
)
commands = [
    [sys.executable, "-m", "platformio", "run", "-e", names[0]],
    [sys.executable, "-m", "platformio", "run", "-e", "nextion", "-t", "manifest"],
    [sys.executable, "-m", "platformio", "run", "-e", names[1]],
]
verify = [
    sys.executable,
    str(ROOT / "scripts" / "verify_release_manifests.py"),
    "--scope", "all",
]
with patch("subprocess.run") as invoke:
    action([], [], fake)
    assert [call.args[0] for call in invoke.call_args_list] == commands + [verify]
    assert all(call.kwargs["cwd"] == str(ROOT) for call in invoke.call_args_list)
    assert all(call.kwargs["check"] is True for call in invoke.call_args_list)

# Any failed firmware step must immediately abort all subsequent builds and
# manifest validation, and report a failed aggregate PlatformIO target.
for index in range(len(commands) + 1):
    failure = subprocess.CalledProcessError(1, (commands + [verify])[index])
    with patch("subprocess.run", side_effect=[None] * index + [failure]) as invoke:
        try:
            action([], [], fake)
        except subprocess.CalledProcessError as error:
            assert error is failure
        else:
            raise AssertionError(f"failure at step {index} was swallowed")
        assert invoke.call_count == index + 1

print("PASS: bare pio run remains Waveshare-only; -e all compiles both ESP32 firmwares")
print("PASS: -e all reuses Nextion TFT releases, stops on failure and verifies manifests")
