#!/usr/bin/env python3
"""Contract tests for shared RuntimeUI, buffer tracking, JSON escaping and WiFi retry.
Both builds retain target-specific local adapters and generated outputs.
"""
from pathlib import Path
import json
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "shared/build"))
import runtimeui_common as common  # noqa: E402

CANONICAL = (
    "RuntimeUi.cpp",
    "BufferUsageTracker.cpp",
)
for name in CANONICAL:
    shared = ROOT / "shared/core" / name
    assert shared.is_file() and len(shared.read_bytes()) > 1000, shared
    for target, adapter in (
        ("src", f'../../shared/core/{name}'),
        ("NextionRemoteDisplay/src", f'../../../shared/core/{name}'),
    ):
        code = (ROOT / target / "Core" / name).read_text(encoding="utf-8")
        assert f'#include "{adapter}"' in code, (target, name)
        assert len(code.splitlines()) <= 3, (target, name)

runtime = (ROOT / "shared/core/RuntimeUi.cpp").read_text(encoding="utf-8")
buffers = (ROOT / "shared/core/BufferUsageTracker.cpp").read_text(encoding="utf-8")
assert "#if !defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)" in runtime
assert "bool RuntimeUiBinaryWriter::writeF64" in runtime
assert "#if !defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)" in buffers
assert '{"mqtt.rx.queue"' in buffers
assert "static_assert((size_t)TrackedBufferId::Count" in buffers

json_header = ROOT / "shared/core/JsonStringWriter.h"
assert "serializeJson(doc, out, outLen - 1U)" in json_header.read_text(encoding="utf-8")
for prefix in ("src", "NextionRemoteDisplay/src"):
    cpp = (ROOT / prefix / "Core/ConfigStore.cpp").read_text(encoding="utf-8")
    assert "JsonStringWriter.h" in cpp
    assert "FlowJsonString::write(" in cpp
    assert 'snprintf(out + pos, outLen - pos, "\\\"%s\\\"", (const char*)m.valuePtr)' not in cpp

helpers = (
    "_find_runtime_ui_files", "_parse_module_ids", "_resolve_module_id",
    "_json_dump", "_c_string", "_write_manifest_json_header",
    "_normalize_lang_code", "_write_alarm_text_catalog_header",
    "_load_text_payload", "_load_i18n_for_runtime_file",
    "_find_i18n_files", "_load_i18n_catalog", "_resolve_i18n_tokens",
)
for name in helpers:
    assert callable(getattr(common, name, None)), name
for path in ("scripts/generate_runtimeui_manifest.py",
             "NextionRemoteDisplay/scripts/generate_runtimeui_manifest.py"):
    script = (ROOT / path).read_text(encoding="utf-8")
    assert "from runtimeui_common import (" in script, path
    for name in helpers:
        assert f"def {name}(" not in script, (path, name)

with tempfile.TemporaryDirectory(prefix="flowio-shared-lot1-") as directory:
    work = Path(directory)
    runtime_dir = work / "WifiModule" / "text"
    runtime_dir.mkdir(parents=True)
    (runtime_dir / "runtimeui.json").write_text(
        json.dumps({"moduleId": "WifiModule", "values": []}), encoding="utf-8"
    )
    (runtime_dir / "runtimeui.fr.json").write_text(
        json.dumps({"moduleId": "WifiModule", "values": [{"valueId": 1}]}),
        encoding="utf-8"
    )
    (runtime_dir / "i18n.fr.json").write_text(
        json.dumps({"translations": {"wifi.test": 'Bonjour "WiFi"'}}),
        encoding="utf-8"
    )
    assert common._find_runtime_ui_files(work, "fr") == [
        runtime_dir / "runtimeui.fr.json"
    ]
    assert common._load_i18n_catalog(work, "fr")["wifi.test"] == 'Bonjour "WiFi"'
    assert common._resolve_i18n_tokens(
        {"label_t": "wifi.test"}, {"wifi.test": "Nom"}
    ) == {"label": "Nom"}
    output = work / "manifest.json"
    common._json_dump(output, {"ok": True})
    assert json.loads(output.read_text(encoding="utf-8"))["ok"] is True

    # Compile a real host C++ consumer, including uint32 millis() rollover tests.
    source = work / "wifi_test.cpp"
    binary = work / "wifi_test"
    source.write_text(r'''
#include "shared/network/WifiRetryPolicy.h"
#include <stdint.h>
int main() {
    using namespace FlowWifiRetry;
    if (BeginSuccessBackoffMs != 1500U || BeginFailureBackoffMs != 8000U) return 1;
    if (!beginAllowed(123U, 0U, 8000U)) return 2;
    if (beginAllowed(20U, 0xFFFFFFF0U, 50U)) return 3;
    if (!beginAllowed(20U, 0xFFFFFFF0U, 30U)) return 4;
    if (!beforeDeadline(0xFFFFFFF0U, 20U)) return 5;
    if (beforeDeadline(25U, 20U)) return 6;
    if (!elapsedMoreThan(20U, 0xFFFFFFF0U, 35U)) return 7;
    if (elapsedMoreThan(20U, 0xFFFFFFF0U, 36U)) return 8;
    return 0;
}
''', encoding="utf-8")
    subprocess.run(
        ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
         "-I", str(ROOT), str(source), "-o", str(binary)], check=True
    )
    subprocess.run([str(binary)], check=True)

for path in ("src/Modules/Network/WifiModule/WifiModule.cpp",
             "NextionRemoteDisplay/src/Modules/Network/WifiModule/WifiModule.cpp"):
    wifi = (ROOT / path).read_text(encoding="utf-8")
    assert "shared/network/WifiRetryPolicy.h" in wifi, path
    assert "FlowWifiRetry::beginAllowed" in wifi, path
    assert "FlowWifiRetry::beforeDeadline" in wifi, path
    assert "FlowWifiRetry::elapsedMoreThan" in wifi, path
    assert "FlowWifiRetry::BeginFailureBackoffMs" in wifi, path

print("PASS: shared RuntimeUI and buffer tracker target adapters")
print("PASS: safe JSON writer use on both targets and common RuntimeUI generator helpers")
print("PASS: WiFi backoff, timeout and millis-wraparound policy on ESP32 and ESP32-S3")
