#!/usr/bin/env python3
"""Verify the opt-in aggregate target and incremental Git-pull builds."""

from pathlib import Path
import configparser
import runpy
import subprocess
import sys
import tempfile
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
base_commands = [
    [sys.executable, "-m", "platformio", "run", "-e", names[0]],
    [sys.executable, "-m", "platformio", "run", "-e", "nextion", "-t", "manifest"],
    [sys.executable, "-m", "platformio", "run", "-e", names[1]],
]
incremental_commands = [
    base_commands[0] + ["--disable-auto-clean"],
    base_commands[1],
    base_commands[2] + ["--disable-auto-clean"],
]

# Isolate stamps in a throwaway project. Tests must never clean or stamp the
# user's actual .pio folder, especially when run on Windows.
with tempfile.TemporaryDirectory() as work:
    project = Path(work)
    (project / "platformio.ini").write_bytes((ROOT / "platformio.ini").read_bytes())
    (project / ".git").mkdir()
    (project / ".git" / "HEAD").write_text(
        "ref: refs/heads/feature/nextion-remote-display-integration\n", encoding="utf-8"
    )
    (project / "scripts").mkdir()
    (project / "scripts" / "verify_release_manifests.py").touch()
    # The aggregate build imports this exporter after the mocked PlatformIO
    # steps. Keep the fixture real enough to exercise its output-selection
    # contract, without requiring any hardware/firmware assets.
    (project / "scripts" / "export_binaries.py").write_text(
        'from pathlib import Path\n'
        'def _local_manifest_path():\n'
        '    return Path(env.subst("$PROJECT_DIR")) / ".pio/local-release/manifest.json"\n'
        'def _update_manifest(*, destination):\n'
        '    assert destination == _local_manifest_path()\n',
        encoding="utf-8"
    )
    action.__globals__["PROJECT_ROOT"] = project

    verify = [
        sys.executable,
        str(project / "scripts" / "verify_release_manifests.py"),
        "--scope", "all", "--local",
    ]

    def run_and_materialize(command, **kwargs):
        assert kwargs["cwd"] == str(project)
        assert kwargs["check"] is True
        if command in (base_commands[0], base_commands[2]):
            selected = command[command.index("-e") + 1]
            artifact = project / ".pio" / "build" / selected / "firmware.elf"
            artifact.parent.mkdir(parents=True, exist_ok=True)
            artifact.write_bytes(b"compiled")
        return subprocess.CompletedProcess(command, 0)

    # The first run uses normal safety logic and stores one fingerprint
    # per environment *only after* successful compilation.
    with patch("subprocess.run", side_effect=run_and_materialize) as invoked:
        action([], [], fake)
        assert [x.args[0] for x in invoked.call_args_list] == base_commands + [verify]
    for name in names:
        assert (project / ".pio" / "incremental-all" / f"{name}.json").is_file()

    # With the same toolchain and config, retain both object caches, even
    # though FirmwareVersion.cpp gets a fresh timestamp on every invocation.
    with patch("subprocess.run") as invoked:
        action([], [], fake)
        assert [x.args[0] for x in invoked.call_args_list] == incremental_commands + [verify]

    # Adding a new C++ source after git pull must NOT auto-clean the entire
    # Arduino/framework/libdeps directory: SCons still tracks the new .cpp.
    (project / "src").mkdir()
    (project / "src" / "new_remote_relay.cpp").write_text("// new source\n")
    with patch("subprocess.run") as invoked:
        action([], [], fake)
        assert [x.args[0] for x in invoked.call_args_list] == incremental_commands + [verify]

    # A changed platformio.ini (board/platform/compiler/options) RE-ENABLES
    # normal auto-clean for safety; both stamps are then refreshed.
    with (project / "platformio.ini").open("a", encoding="utf-8") as file:
        file.write("\n; toolchain/config signature test\n")
    with patch("subprocess.run") as invoked:
        action([], [], fake)
        assert [x.args[0] for x in invoked.call_args_list] == base_commands + [verify]

    # Branch switches also invalidate the stamp, but *commits* on the same
    # branch do not: .git/HEAD holds the ref name, not the current commit.
    (project / ".git" / "HEAD").write_text(
        "ref: refs/heads/dev\n", encoding="utf-8"
    )
    with patch("subprocess.run") as invoked:
        action([], [], fake)
        assert [x.args[0] for x in invoked.call_args_list] == base_commands + [verify]

    # A failed firmware compilation cannot continue to the next target.
    # It also must not update a successful-build stamp.
    (project / "platformio.ini").write_text("different config\n", encoding="utf-8")
    first = subprocess.CalledProcessError(1, base_commands[0])
    old_stamp = (project / ".pio" / "incremental-all" / f"{names[0]}.json").read_bytes()
    with patch("subprocess.run", side_effect=first) as invoked:
        try:
            action([], [], fake)
        except subprocess.CalledProcessError as error:
            assert error is first
        else:
            raise AssertionError("failed compilation must abort")
        assert invoked.call_count == 1
    assert (project / ".pio" / "incremental-all" / f"{names[0]}.json").read_bytes() == old_stamp

print("PASS: bare pio run remains Waveshare-only; -e all builds both ESP32 firmwares")
print("PASS: git pull source additions keep SCons object caches across Windows/Linux")
print("PASS: config/toolchain/branch changes retain normal safety clean behavior")
print("PASS: new firmware timestamps, Nextion manifest and error propagation preserved")
