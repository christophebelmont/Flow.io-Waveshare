#!/usr/bin/env python3
"""Generate timestamped build references without invalidating all C++ objects.

The version stays YYYYMMDD.HHMMSS on every PlatformIO build. Only
Core/FirmwareVersion.cpp includes the generated build-local header, so
changing the timestamp only recompiles that translation unit and relinks.
"""

from datetime import datetime
from pathlib import Path
import json
import sys

scripts_dir = str(Path.cwd() / "scripts")
if scripts_dir not in sys.path:
    sys.path.insert(0, scripts_dir)

from version_utils import normalize_config_string

Import("env")  # type: ignore[name-defined]

core_version = normalize_config_string(env.GetProjectOption("custom_version", "0.0.0"))
build_ref = datetime.now().strftime("%Y%m%d.%H%M%S")
full_version = f"{core_version}+{build_ref}"

# Keep this generated file inside the environment's ignored .pio/build folder.
build_dir = Path(env.subst("$BUILD_DIR")).resolve()
build_dir.mkdir(parents=True, exist_ok=True)
generated_header = build_dir / "FlowBuildReference_Generated.h"
content = (
    "#pragma once\n"
    f"#define FLOW_BUILD_REF {json.dumps(build_ref)}\n"
    f"#define FLOW_FIRMWARE_VERSION_FULL {json.dumps(full_version)}\n"
)
if not generated_header.exists() or generated_header.read_text(encoding="utf-8") != content:
    generated_header.write_text(content, encoding="utf-8")

# A stable include path does not change the global compile signature.
# No timestamp-dependent CPPDEFINES: only FirmwareVersion.cpp is rebuilt.
env.Append(CPPPATH=[str(build_dir)])
print(f"[build-version] core={core_version} build_ref={build_ref} full={full_version}")
