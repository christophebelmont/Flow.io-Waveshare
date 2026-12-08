#!/usr/bin/env python3
"""Verify common wire IDs and Nextion model detection without ESP hardware."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

def read(path):
    return (ROOT / path).read_text(encoding="utf-8")

assert '#include "../../../shared/hmi/HmiUdpProtocol.h"' in read("src/Core/Hmi/HmiUdpProtocol.h")
assert '#include "../../../../shared/hmi/HmiUdpProtocol.h"' in read(
    "NextionRemoteDisplay/src/Core/Hmi/HmiUdpProtocol.h")
assert '#include "../../../shared/hmi/HmiUdpProtocol.cpp"' in read("src/Core/Hmi/HmiUdpProtocol.cpp")
assert '#include "../../../../shared/hmi/HmiUdpProtocol.cpp"' in read(
    "NextionRemoteDisplay/src/Core/Hmi/HmiUdpProtocol.cpp")

# Each target continues to include its own compact forwarding header,
# but shared/hmi/ owns events, wire protocol and view declarations.
assert '#include "../../../../shared/hmi/HmiDriverTypes.h"' in read(
    "src/Modules/HMIModule/Drivers/HmiDriverTypes.h")
assert '#include "../../../../../shared/hmi/HmiDriverTypes.h"' in read(
    "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/HmiDriverTypes.h")
shared_types = read("shared/hmi/HmiDriverTypes.h")
assert '#include "HmiEventTypes.h"' in shared_types
assert '"Core/Services/IHmi.h"' in shared_types
assert '"Modules/HMIModule/ConfigMenuModel.h"' in shared_types
assert "class IHmiDriver" in shared_types

events = read("shared/hmi/HmiEventTypes.h")
assert '#include "HmiCommandIds.h"' in events
assert "enum class HmiEventType" in events
assert "HMI_HOME_STATE_WINTER_MODE = 6" in events
assert "HMI_HOME_STATE_FILLING_ON = 12" in events
command_ids = read("shared/hmi/HmiCommandIds.h")
assert "HomeFillingToggle = 19" in command_ids
for driver_path in (
    "src/Modules/HMIModule/Drivers/NextionDriver.cpp",
    "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp",
):
    driver = read(driver_path) + read("shared/hmi/NextionDriverUart.inc") + read("shared/hmi/NextionWireConstants.h")
    assert "HOME_ACTION_FILLING_TOGGLE = 19" in driver, driver_path
    assert "case HOME_ACTION_FILLING_TOGGLE:" in driver, driver_path
    assert "out.command = HmiCommandId::HomeFillingToggle;" in driver, driver_path
server = read("src/Modules/HMIModule/HMIModule.cpp")
assert "case HmiCommandId::HomeFillingToggle:" in server
assert 'executeCommandBool_("poollogic.fill_pump.write", !current)' in server
assert "readPoolDeviceActualOn_(fillingDeviceSlot_, current)" in server
assert "bits |= (1UL << HMI_HOME_STATE_FILLING_ON)" in server
pl = read("src/Modules/PoolLogicModule/PoolLogicCommands.cpp")
assert '"poollogic.fill_pump.write", "poollogic.fill_pump.toggle"' in pl
assert "HMI_HOME_ALARM_PSI = 5" in events
assert "struct HmiEvent" in events

config_view = read("shared/hmi/HmiViews/ConfigMenuView.h")
assert "struct ConfigMenuRowViewTemplate" in config_view
assert "struct ConfigMenuViewTemplate" in config_view
assert "char key[KeyCapacity]{};" in config_view
assert "ConfigMenuRowViewTemplate<KeyCapacity> rows[6]{};" in config_view
assert "using ConfigMenuView = ConfigMenuViewTemplate<64>;" in read(
    "src/Modules/HMIModule/ConfigMenuModel.h")
assert "using ConfigMenuView = ConfigMenuViewTemplate<28>;" in read(
    "NextionRemoteDisplay/src/Modules/HMIModule/ConfigMenuModel.h")
assert "RowsPerPage = 6;" in read("src/Modules/HMIModule/ConfigMenuModel.h")
assert "RowsPerPage = 6;" in read("NextionRemoteDisplay/src/Modules/HMIModule/ConfigMenuModel.h")
for model in ("src/Modules/HMIModule/ConfigMenuModel.h",
              "NextionRemoteDisplay/src/Modules/HMIModule/ConfigMenuModel.h"):
    assert "struct ConfigMenuView {" not in read(model)
    assert "struct ConfigMenuRowView {" not in read(model)
# Adapter headers must contain no local enum/struct/class definitions.
for stub in (
    "src/Modules/HMIModule/Drivers/HmiDriverTypes.h",
    "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/HmiDriverTypes.h",
):
    body = read(stub)
    assert "enum class " not in body and "class IHmiDriver" not in body
    assert "struct HmiEvent" not in body

protocol = read("shared/hmi/HmiUdpProtocol.h")
wire = read("shared/hmi/HmiWireTypes.h")
assert '#include "HmiWireTypes.h"' in protocol
assert "HMI_UDP_VERSION = 7;" in wire
assert "HMI_UDP_PORT = 42110;" in wire
assert "HMI_UDP_MAX_PACKET = 512;" in wire
assert "HMI_UDP_CONFIG_SNAPSHOT_ROWS = 6;" in wire
assert "ConfigViewSnapshot = 34" in wire
assert "sizeof(HmiUdpHeader) == 13" in wire
assert "sizeof(HmiUdpConfigViewSnapshotPayload) == 345" in wire
assert "struct HmiUdpHeader {" not in protocol

remote = read("NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp") + read("shared/hmi/NextionDriverUart.inc")
client = read("NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp")
assert "NextionPagePolicy::hasModernLayout" in remote
assert 'LegacyLayoutVersion = "6.0.0"' in read("shared/hmi/NextionPagePolicy.h")
assert "identityDetected_" in remote
assert "NX4832K035" in read("shared/hmi/NextionPagePolicy.h")
assert 'const bool fullRowMenu = isFullRowMenuLayout_()' in remote
assert 'NextionPagePolicy::fullRowMenu(displayIdentity_' in remote
assert "parseNextionConnectResponse(response, detected)" in remote
assert "if (!homeStateKnown_) return false;" in remote
assert "HMI_HOME_STATE_AUTO_MODE" in remote
assert "HMI_HOME_STATE_WINTER_MODE" in remote
assert "case HOME_ACTION_ORP_AUTO_MODE_TOGGLE:" not in remote
assert "case HOME_ACTION_PH_AUTO_MODE_TOGGLE:" not in remote
assert "HomeOrpAutoModeToggle" not in remote
assert "HomePhAutoModeToggle" not in remote
assert "HmiCommandId::HomeOperatingModeSet" in remote
assert "HmiCommandId::HomeOperatingModeCycle" in remote
assert "HmiCommandId::HomeWinterModeSelect" in remote
assert "nextion_.detectDisplayIdentity()" in client
portal = read("NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp")
assert "canonical_tft_filename_required" in portal
assert "tft_model_mismatch" in portal
assert "nextion_model_not_detected" in portal
assert "parseNextionArtifactFilename(portalNextionFilename_" in portal
assert "isNextionDisplayCompatible(connectedDisplay, targetModel)" in portal

assert "HMI_DISPLAY_MODEL_TEXT_MAX" in read("shared/hmi/HmiDisplayIdentity.h")
assert "HmiDisplayIdentity" in read("shared/hmi/NextionDisplayIdentity.h")

cpp = r"""
#include "HmiCommandIds.h"
#include "NextionDisplayIdentity.h"
#include "HmiEventTypes.h"
#include "HmiWireTypes.h"
#include "HmiViews/ConfigMenuView.h"
#include <string.h>
#include <stddef.h>

using FlowView = ConfigMenuViewTemplate<64>;
using RemoteView = ConfigMenuViewTemplate<28>;
static_assert(sizeof(((ConfigMenuRowViewTemplate<64>*)nullptr)->key) == 64, "S3 key capacity changed");
static_assert(sizeof(((ConfigMenuRowViewTemplate<28>*)nullptr)->key) == 28, "Remote key capacity changed");
static_assert(sizeof(((FlowView*)nullptr)->rows) / sizeof(ConfigMenuRowViewTemplate<64>) == 6, "S3 row count changed");
static_assert(sizeof(((RemoteView*)nullptr)->rows) / sizeof(ConfigMenuRowViewTemplate<28>) == 6, "Remote row count changed");
static_assert(sizeof(HmiUdpHeader) == 13, "UDP header ABI changed");
static_assert(sizeof(HmiUdpConfigRowPayload) == 52, "UDP row ABI changed");
static_assert(sizeof(HmiUdpConfigViewSnapshotPayload) == 345, "UDP view ABI changed");
static_assert(HMI_UDP_VERSION == 7 && HMI_UDP_CONFIG_SNAPSHOT_ROWS == 6, "UDP version/row count changed");
static_assert(HMI_HOME_STATE_WINTER_MODE == 6, "Home state wire contract changed");
static_assert((uint8_t)HmiEventType::DisplayWake == 17, "HMI event IDs changed");

static_assert((uint8_t)HmiCommandId::HomeOperatingModeSet == 2, "wrong command 2");
static_assert((uint8_t)HmiCommandId::HomeOperatingModeCycle == 5, "wrong command 5");
static_assert((uint8_t)HmiCommandId::HomeWinterModeSelect == 8, "wrong command 8");

int main() {
    HmiDisplayIdentity model{};
    if (!parseNextionConnectResponse(
      "comok 1,38024-0,NX4832K035_011R,99,61488,D264B8204F0E1828,16777216",
      model)) return 1;
    if (strcmp(model.compatibility, "NX4832K035_011") != 0) return 2;
    if (model.touchType != HmiDisplayTouchType::Resistive) return 3;
    if (!parseNextionDisplayModel("NX8048P050_011C", model)) return 4;
    if (strcmp(model.compatibility, "NX8048P050_011") != 0) return 5;
    if (!parseNextionDisplayModel("NX8048P070_011R", model)) return 6;
    if (strcmp(model.compatibility, "NX8048P070_011") != 0) return 7;
    if (!isNextionDisplayCompatible(model, "NX8048P070_011")) return 13;
    if (isNextionDisplayCompatible(model, "NX8048P050_011")) return 14;
    char hw[HMI_DISPLAY_MODEL_TEXT_MAX]{};
    char ver[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    if (!parseNextionArtifactFilename(
      "FlowIO_Nextion_NX8048P070_011-7.0.0.tft",
      hw, sizeof(hw), ver, sizeof(ver))) return 8;
    if (strcmp(hw, "NX8048P070_011") != 0) return 9;
    if (strcmp(ver, "7.0.0") != 0) return 10;
    if (compareNextionVersions("6.0.0", "7.0.0") >= 0) return 11;
    if (compareNextionVersions("7.0.0", "6.0.0") <= 0) return 12;
    return 0;
}
"""
with tempfile.TemporaryDirectory(prefix="flowio-shared-hmi-") as directory:
    src = Path(directory) / "check.cpp"
    binary = Path(directory) / "check"
    src.write_text(cpp, encoding="utf-8")
    subprocess.run(
        ["g++", "-std=c++17", "-Wall", "-Wextra",
         "-I", str(ROOT / "shared/hmi"),
         str(src), str(ROOT / "shared/hmi/NextionDisplayIdentity.cpp"),
         "-o", str(binary)],
        check=True, cwd=ROOT,
    )
    subprocess.run([str(binary)], check=True, cwd=ROOT)
print("PASS: common HMI wire v7 binary layout, event IDs, 64/28-byte view keys")
print("PASS: ESP32/ESP32-S3 Nextion identity parser")
print("PASS: v6 legacy mode mapping; v7 3.5 hotspots gated by model identity")

