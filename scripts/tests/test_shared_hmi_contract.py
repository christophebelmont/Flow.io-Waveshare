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

# Every wire-facing HMI event/driver type has ONE authoritative header.
# Target-specific includes resolve their own IHmi/ConfigMenuModel, while the
# shared header contains common enums, state bits, events and driver ABI.
assert '#include "../../../../shared/hmi/HmiDriverTypes.h"' in read(
    "src/Modules/HMIModule/Drivers/HmiDriverTypes.h")
assert '#include "../../../../../shared/hmi/HmiDriverTypes.h"' in read(
    "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/HmiDriverTypes.h")
shared_types = read("shared/hmi/HmiDriverTypes.h")
assert '#include "HmiCommandIds.h"' in shared_types
assert '"Core/Services/IHmi.h"' in shared_types
assert '"Modules/HMIModule/ConfigMenuModel.h"' in shared_types
assert "class IHmiDriver" in shared_types
assert "enum class HmiEventType" in shared_types
assert "HMI_HOME_STATE_WINTER_MODE = 6" in shared_types
assert "HMI_HOME_ALARM_PSI = 5" in shared_types
# Adapter headers must contain no local enum/struct/class definitions.
for stub in (
    "src/Modules/HMIModule/Drivers/HmiDriverTypes.h",
    "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/HmiDriverTypes.h",
):
    body = read(stub)
    assert "enum class " not in body and "class IHmiDriver" not in body
    assert "struct HmiEvent" not in body

protocol = read("shared/hmi/HmiUdpProtocol.h")
assert "HMI_UDP_VERSION = 7;" in protocol
assert "HMI_UDP_PORT = 42110;" in protocol
assert "HMI_UDP_MAX_PACKET = 512;" in protocol
assert "ConfigViewSnapshot = 34" in protocol

remote = read("NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp")
client = read("NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp")
assert 'strcmp(displayVersion_, "7.0.0") == 0' in remote
assert "identityDetected_" in remote and "NX4832K035" in remote
assert 'const bool threeDMenu = isFullRowMenuLayout_()' in remote
assert "parseNextionConnectResponse(response, detected)" in remote
assert "if (!homeStateKnown_) return false;" in remote
assert "HMI_HOME_STATE_AUTO_MODE" in remote
assert "HMI_HOME_STATE_WINTER_MODE" in remote
assert "case HOME_ACTION_ORP_AUTO_MODE_TOGGLE:" in remote
assert "case HOME_ACTION_PH_AUTO_MODE_TOGGLE:" in remote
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
#include <string.h>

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
print("PASS: common HMI wire v7, stable command IDs, ESP32/ESP32-S3 identity parser")
print("PASS: v6 legacy mode mapping; v7 3.5 hotspots gated by model identity")
