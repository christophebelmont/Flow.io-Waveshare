#!/usr/bin/env python3
"""Verify canonical shared Core and isolated S3/remote model generation."""
from pathlib import Path
import os
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HEADERS = (
    "ConfigBranchRef.h", "DataModel.h", "ModulePassive.h", "Runtime.h",
    "ServiceBinding.h", "SnprintfCheck.h", "Types/IpV4.h",
    "Services/IEventBus.h", "Services/II2cBus.h", "Services/ILocale.h",
    "Services/INTP.h", "Services/INetworkAccess.h", "Services/ITime.h",
    "Services/ITimeScheduler.h", "Services/IWebInterface.h",
    "ServiceRegistry.h", "LogSinkRegistry.h", "SystemStats.h",
)
IMPLS = ("ServiceRegistry.cpp", "LogSinkRegistry.cpp", "SystemStats.cpp")

for relative in (*HEADERS, *IMPLS):
    canonical = ROOT / "shared/core" / relative
    assert canonical.is_file() and canonical.stat().st_size > 30, canonical
    for root in (ROOT / "src", ROOT / "NextionRemoteDisplay/src"):
        stub = root / "Core" / relative
        assert stub.is_file(), stub
        text = stub.read_text(encoding="utf-8")
        expected = os.path.relpath(canonical, stub.parent).replace(os.sep, "/")
        assert f'#include "{expected}"' in text, stub
        assert len(text.splitlines()) <= 3, stub
        assert (stub.parent / expected).resolve() == canonical.resolve(), stub
        if relative.endswith(".h"):
            assert "#pragma once" in text, stub

host_cpp = r"""
#include "Core/ConfigBranchRef.h"
#include "Core/ServiceBinding.h"
#include "Core/Types/IpV4.h"
#include "Core/Services/ITimeScheduler.h"
#include "Core/Services/INTP.h"
static_assert(TIME_SCHED_MAX_SLOTS == 16, "schedule ABI changed");
static_assert(sizeof(IpV4) == 4, "IPv4 ABI changed");
static_assert(packConfigBranchRef({1, 2}) == 258, "branch packing changed");
struct Worker { int f(int x) { return x + 1; } };
int main() {
    Worker worker;
    auto fn = ServiceBinding::bind<&Worker::f>;
    return fn(&worker, 1) == 2 ? 0 : 1;
}
"""
with tempfile.TemporaryDirectory(prefix="flowio-shared-core-") as directory:
    work = Path(directory)
    source = work / "check.cpp"
    binary = work / "check"
    source.write_text(host_cpp, encoding="utf-8")
    for root in (ROOT / "src", ROOT / "NextionRemoteDisplay/src"):
        subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-I", str(root), str(source), "-o", str(binary)],
                       check=True, cwd=ROOT)
        subprocess.run([str(binary)], check=True, cwd=ROOT)

    common = ROOT / "shared/build/generate_datamodel.py"
    assert common.is_file()
    for entry in ("scripts/generate_datamodel.py",
                  "NextionRemoteDisplay/scripts/generate_datamodel.py"):
        text = (ROOT / entry).read_text(encoding="utf-8")
        assert "_SHARED.read_text(" in text, entry
        assert "FLOW_DATAMODEL_SOURCE_ROOT" in text, entry
        assert "def _parse_entry" not in text, entry

    def generate(root: Path, name: str):
        models = root / "src/Modules" / name
        models.mkdir(parents=True)
        (models / f"{name}ModuleDataModel.h").write_text(
            f"// MODULE_DATA_MODEL: {name}State {name.lower()}\n",
            encoding="utf-8")
        (models / f"{name}Runtime.h").write_text(
            "// RUNTIME_PUBLIC\n", encoding="utf-8")
        runpy.run_path(str(common), init_globals={
            "FLOW_DATAMODEL_SOURCE_ROOT": str(root),
        })
        generated = root / "src/Core/Generated"
        data = (generated / "ModuleDataModel_Generated.h").read_text(
            encoding="utf-8")
        runtime = (generated / "ModuleRuntime_Generated.h").read_text(
            encoding="utf-8")
        assert f"{name}State {name.lower()};" in data
        assert f'Modules/{name}/{name}ModuleDataModel.h' in data
        assert f'Modules/{name}/{name}Runtime.h' in runtime
        assert "Do not edit manually" in data
        return generated, data, runtime

    waveshare, flow_text, flow_runtime = generate(work / "waveshare", "Flow")
    remote, remote_text, remote_runtime = generate(work / "remote", "Remote")
    assert waveshare != remote
    assert "RemoteState" not in flow_text and "FlowState" not in remote_text
    assert "RemoteRuntime" not in flow_runtime and "FlowRuntime" not in remote_runtime

print("PASS: shared Core adapters/ABI and independent S3/remote datamodel outputs")
