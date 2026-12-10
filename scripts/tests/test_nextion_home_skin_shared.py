#!/usr/bin/env python3
"""Native/source contract tests for the shared Nextion Origin/Anim policy."""
from pathlib import Path
import subprocess
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[2]
local = (ROOT / "src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text() + (ROOT / "shared/hmi/NextionDriverUart.inc").read_text()
remote = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text() + (ROOT / "shared/hmi/NextionDriverUart.inc").read_text()
local_h = (ROOT / "src/Modules/HMIModule/Drivers/NextionDriver.h").read_text() + (ROOT / "shared/hmi/NextionDriver.h").read_text()
remote_h = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.h").read_text() + (ROOT / "shared/hmi/NextionDriver.h").read_text()

for driver, header in ((local, local_h), (remote, remote_h)):
    assert "NextionHomeSkin::Navigation homeNavigation_;" in header
    for method in ("onVersionDetected", "requestHome", "sync", "cacheStateBits",
                   "needsSwitch", "homeCommand", "logicalPage", "reportActive",
                   "legacyReturnNeedsRedirect"):
        assert f"homeNavigation_.{method}(" in driver
    wake = driver[driver.index("if (b == NEXTION_RSP_WAKE)"): ]
    assert wake.index("onWake_()") < wake.index("HmiEventType::DisplayWake")
    handler = driver.split("void NextionDriver::onWake_()", 1)[1].split("bool NextionDriver::wakeFromSleep()", 1)[0]
    assert handler.index("needsHomeReloadAfterWake(") < handler.index("requestHomePage()")
    for duplicate in ("dualHomeAvailable_", "nativeHomeNavigation_",
                      "preferredHomeAnim_", "activeHomeAnim_"):
        assert duplicate not in header and duplicate not in driver
# Lock the actual native page IDs and load-frame ordering used by both drivers.
source = ROOT / "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source"
with (source / "app.toml").open("rb") as stream:
    pages = tomllib.load(stream)["pages"]
assert pages[1] == "pageHome" and pages[10] == "pageHomeAnim"
origin = (source / "pages/pageHome.nx").read_text().split("on pageHome.loadend:", 1)[0]
anim = (source / "pages/pageHomeAnim.nx").read_text().split("on pageHomeAnim.loadend:", 1)[0]
assert origin.index("printh 23 02 50 00") < origin.index("printh 23 03 60 03 00")
assert "printh 23 03 60 12 01" not in origin
assert anim.index("printh 23 02 50 00") < anim.index("printh 23 03 60 12 01") < anim.index("printh 23 03 60 03 00")
controller = (ROOT / "src/Modules/HMIModule/HMIModule.cpp").read_text()
client = (ROOT / "NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp").read_text()
assert "if (stateOnly) pending &= kHomePublishStateBits;" in controller
assert "(homePageVisible_ || functionsPageVisible_())" in controller
assert "queueHomePublish_(homePageVisible_ ? kHomePublishAll : kHomePublishStateBits);" in controller
assert "NextionPagePolicy::showConnectionIndicator(visible, identity)" in client
assert "homeNavigation_.reset(true);" in local
assert "homeNavigation_.reset();" in remote

src = r"""
#include "shared/hmi/NextionHomeSkin.h"
#include "shared/hmi/NextionPagePolicy.h"
#include <assert.h>
#include <string.h>
int main() {
    HmiDisplayIdentity small{}, large{}, unknown{};
    strcpy(small.compatibility, "NX4832K035_011");
    strcpy(large.compatibility, "NX8048P050_011");
    assert(NextionPagePolicy::isFunctionsPage(4, small, "7.0.0"));
    assert(!NextionPagePolicy::isFunctionsPage(4, large, "7.0.0"));
    strcpy(large.compatibility, "NX8048P070_011");
    assert(!NextionPagePolicy::isFunctionsPage(4, large, "7.0.0"));
    assert(!NextionPagePolicy::isFunctionsPage(4, small, "6.0.0"));
    assert(!NextionPagePolicy::isFunctionsPage(4, unknown, "7.0.0"));
    assert(!NextionPagePolicy::isFunctionsPage(4, small, nullptr));
    assert(!NextionPagePolicy::isFunctionsPage(1, small, "7.0.0"));
    assert(NextionPagePolicy::needsHomeReloadAfterWake(true, false, small, "7.0.0"));
    assert(!NextionPagePolicy::needsHomeReloadAfterWake(false, false, small, "7.0.0"));
    assert(!NextionPagePolicy::needsHomeReloadAfterWake(true, true, small, "7.0.0"));
    assert(!NextionPagePolicy::needsHomeReloadAfterWake(true, false, large, "7.0.0"));
    assert(!NextionPagePolicy::needsHomeReloadAfterWake(true, false, unknown, "7.0.0"));
    assert(!NextionPagePolicy::needsHomeReloadAfterWake(true, false, small, "6.0.0"));
    assert(!NextionPagePolicy::needsHomeReloadAfterWake(true, false, small, nullptr));
    assert(!NextionPagePolicy::showConnectionIndicator(true, small));
    assert(NextionPagePolicy::showConnectionIndicator(true, large));
    assert(!NextionPagePolicy::showConnectionIndicator(false, large));
    assert(!NextionHomeSkin::supportsDualHome("6.0.0", false, 0));
    assert(NextionHomeSkin::supportsDualHome("8.0.0", true, 1));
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
    using namespace NextionHomeSkin;
    Navigation nav;
    int reads = 0, writes = 0, commands = 0;
    bool native = true, marker = true, writeOk = true, commandOk = true;
    uint32_t written = 99;
    const char* sent = nullptr;
    auto read = [&](const char* name, uint32_t& value, uint16_t timeout) {
        assert(timeout == 140U);
        ++reads;
        if (strcmp(name, DualHomeProbe) == 0) { value = 1; return marker; }
        assert(strcmp(name, NativeHomeSkinProbe) == 0);
        value = 2;
        return native;
    };
    auto write = [&](const char* name, uint32_t value) {
        ++writes;
        assert(strcmp(name, NativeHomeSkin) == 0);
        written = value;
        return writeOk;
    };
    auto send = [&](const char* cmd) { ++commands; sent = cmd; return commandOk; };
    nav.setPreferred(true);
    nav.reset(true);
    nav.probe(true, "7.0.0", read);
    assert(reads == 2 && nav.dualHomeAvailable());
    assert(nav.requestHome(write, send));
    assert(written == 1 && strcmp(sent, AnimPageCommand) == 0 && !nav.needsSwitch());
    assert(!nav.legacyReturnNeedsRedirect(true, true));
    nav.cacheStateBits(0);
    assert(nav.needsSwitch());
    writeOk = false;
    int beforeCommands = commands;
    assert(!nav.requestHome(write, send) && commands == beforeCommands && nav.needsSwitch());
    writeOk = true; commandOk = false;
    assert(!nav.requestHome(write, send) && nav.needsSwitch());
    commandOk = true;
    assert(nav.requestHome(write, send) && written == 0 && !nav.needsSwitch());
    nav.reportActive(true);
    assert(nav.needsSwitch());
    assert(nav.logicalPage(10, 0) == 0);
    assert(nav.logicalPage(1, 0) == 0);

    // Flow.io keeps the configured Anim selection while only the panel
    // sleeps/reboots into its default Origin. A shared logical PAGE by
    // itself cannot identify the skin until the HMI has announced HomeSync.
    nav.setPreferred(true);
    assert(nav.requestHome(write, send));
    nav.beginHomeLoad();
    assert(!nav.needsSwitch()); // no premature redirect during load
    nav.confirmHomeLoad(); // Origin has no Anim capability frame
    assert(nav.needsSwitch());
    assert(nav.requestHome(write, send) && written == 1 &&
           strcmp(sent, AnimPageCommand) == 0);
    nav.beginHomeLoad();
    nav.reportActive(true); // actual Anim capability before HomeSync
    nav.confirmHomeLoad();
    assert(!nav.needsSwitch()); // no loop
    // If custom frames are lost, physical sendme is authoritative.
    assert(nav.reportNativePage(NativeOriginPage));
    assert(nav.needsSwitch());
    assert(nav.reportNativePage(NativeAnimPage));
    assert(!nav.needsSwitch());
    assert(!nav.reportNativePage(2U)); // menu must not change skin
    assert(!nav.needsSwitch());
    nav.setPreferred(false);
    assert(nav.needsSwitch());
    assert(nav.requestHome(write, send) && written == 0);
    nav.beginHomeLoad();
    nav.confirmHomeLoad();
    assert(!nav.needsSwitch()); // preference Origin also works

    nav.reset();
    native = false;
    nav.probe(true, "7.0.0", read);
    nav.setPreferred(true);
    int beforeWrites = writes;
    assert(nav.requestHome(write, send) && writes == beforeWrites);
    assert(nav.legacyReturnNeedsRedirect(true, true));
    assert(!nav.legacyReturnNeedsRedirect(false, true));
    assert(!nav.legacyReturnNeedsRedirect(true, false));

    nav.reset(true);
    marker = false;
    nav.probe(true, "7.0.0", read);
    assert(!nav.dualHomeAvailable());
    assert(nav.requestHome(write, send) && strcmp(sent, OriginPageCommand) == 0);
    assert(writes == beforeWrites && nav.logicalPage(10, 0) == 10);
    int beforeReads = reads;
    nav.probe(true, "6.0.0", read);
    assert(reads == beforeReads + 1 && !nav.dualHomeAvailable());
    beforeReads = reads;
    nav.probe(false, "7.0.0", read);
    assert(reads == beforeReads);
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
print("PASS: shared Origin/Anim state machine, native/legacy fallback, UART failure handling, unchanged UDP bit assignment")
