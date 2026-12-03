#!/usr/bin/env python3
"""Native/source contract tests for the shared Nextion Origin/Anim policy."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
local = (ROOT / "src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text()
remote = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text()
remote_h = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.h").read_text()

assert '#include "../../../../shared/hmi/NextionHomeSkin.h"' in local
assert '#include "../../../../../shared/hmi/NextionHomeSkin.h"' in remote
for driver in (local, remote):
    assert "NextionHomeSkin::DualHomeProbe" in driver
    assert "NextionHomeSkin::supportsDualHome(" in driver
    assert "NextionHomeSkin::wantsAnim(stateBits)" in driver
    assert "NextionHomeSkin::needsSwitch(" in driver
    assert "NextionHomeSkin::pageCommand(" in driver
    assert "NextionHomeSkin::logicalPageFromNativeReport(" in driver
    assert "activeHomeAnim_ = (out.value == 1U)" in driver
    assert "activeHomeAnim_ = false;" in driver
assert "bool dualHomeAvailable_ = false;" in remote_h

src = r"""
#include "shared/hmi/NextionHomeSkin.h"
#include <assert.h>
#include <string.h>
int main() {
    assert(!NextionHomeSkin::supportsDualHome("6.0.0", true, 1));
    assert(!NextionHomeSkin::supportsDualHome("7.0.0", false, 1));
    assert(!NextionHomeSkin::supportsDualHome("7.0.0", true, 0));
    assert(NextionHomeSkin::supportsDualHome("7.0.0", true, 1));
    assert(!NextionHomeSkin::wantsAnim(0));
    assert(NextionHomeSkin::wantsAnim(1UL << HMI_HOME_STATE_ANIM_SKIN));
    assert(!NextionHomeSkin::wantsAnim(1UL << HMI_HOME_STATE_WIFI_READY));
    assert(strcmp(NextionHomeSkin::pageCommand(false, true), "page pageHome") == 0);
    assert(strcmp(NextionHomeSkin::pageCommand(true, false), "page pageHome") == 0);
    assert(strcmp(NextionHomeSkin::pageCommand(true, true), "page pageHomeAnim") == 0);
    assert(!NextionHomeSkin::needsSwitch(false, true, false));
    assert(NextionHomeSkin::needsSwitch(true, true, false));
    assert(NextionHomeSkin::needsSwitch(true, false, true));
    assert(!NextionHomeSkin::needsSwitch(true, true, true));
    // Native sendme returns physical page10 for pageHomeAnim. Do not
    // confuse it with the unchanged logical PAGE=10 for Config.
    assert(NextionHomeSkin::logicalPageFromNativeReport(10, true, 0) == 0);
    assert(NextionHomeSkin::logicalPageFromNativeReport(10, true, 1) == 1);
    assert(NextionHomeSkin::logicalPageFromNativeReport(10, false, 0) == 10);
    assert(NextionHomeSkin::logicalPageFromNativeReport(2, true, 0) == 2);
    return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="nextion-skins-") as temp:
    file = Path(temp) / "policy.cpp"
    binary = Path(temp) / "policy"
    file.write_text(src)
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-I", str(ROOT), str(file), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: shared Origin/Anim policy, missing-marker fallback, unchanged UDP bit assignment")
