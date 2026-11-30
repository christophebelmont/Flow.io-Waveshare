#!/usr/bin/env python3
"""Keep a fresh RemoteDisplay build timestamp without a full C++ rebuild."""

from datetime import datetime
from pathlib import Path
import json

Import("env")  # type: ignore[name-defined]


def _strip_quotes(value: str) -> str:
    # platformio.ini uses a single-quoted string containing C++ double
    # quotes: '"1.0.1"'. Remove BOTH layers before exporting FirmwareInfo
    # to the UDP transport; embedded quotes are rejected by Flow.io.
    value = value.strip()
    while len(value) >= 2 and value[0] == value[-1] and value[0] in ("'", '"'):
        value = value[1:-1].strip()
    return value


core_version = _strip_quotes(str(env.GetProjectOption("custom_version", "0.0.0")))
build_ref = datetime.now().strftime("%Y%m%d.%H%M%S")
full_version = f"{core_version}+{build_ref}"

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

env.Append(CPPPATH=[str(build_dir)])
print(f"[build-version] core={core_version} build_ref={build_ref} full={full_version}")
