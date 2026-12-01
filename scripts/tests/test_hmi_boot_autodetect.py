#!/usr/bin/env python3
"""Boot-only HMI transport arbitration regression (host and source contracts).

No hot UART/UDP switches: local Nextion identity/version takes precedence,
otherwise the RemoteDisplay service waits for its authenticated UDP Hello.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
header = ROOT / "src/Modules/HMIModule/HmiBootTransport.h"
module = (ROOT / "src/Modules/HMIModule/HMIModule.cpp").read_text(encoding="utf-8")
module_header = (ROOT / "src/Modules/HMIModule/HMIModule.h").read_text(encoding="utf-8")
udp = (ROOT / "src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.cpp").read_text(encoding="utf-8")

assert header.is_file()
assert '"transport", "hmi/nextion"' in module_header
assert 'nullptr, "transport", "hmi/nextion"' in module_header
assert '"motion_io_id", "hmi/nextion"' in module_header
config_types = (ROOT / "src/Core/ConfigTypes.h").read_text(encoding="utf-8")
config_store = (ROOT / "src/Core/ConfigStore.cpp").read_text(encoding="utf-8")
config_header = (ROOT / "src/Core/ConfigStore.h").read_text(encoding="utf-8")
config_ui = (ROOT / "data/webinterface/app.js").read_text(encoding="utf-8")
nextion_menu = (ROOT / "src/Modules/HMIModule/ConfigMenuModel.cpp").read_text(encoding="utf-8")
udp_header = (ROOT / "src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.h").read_text(encoding="utf-8")
assert "bool readOnly = false;" in config_types
assert "m.readOnly = var.readOnly;" in config_header
assert "if (var.readOnly ||" in config_header
assert "if (m.readOnly) continue;" in config_store
assert 'if (m.readOnly)' in config_store
assert "moduleName === 'hmi/nextion' && key === 'transport'" in config_ui
assert 'strcmp(module, "hmi/nextion") == 0 && strcmp(key, "transport") == 0' in nextion_menu
assert '"token", "hmi/nextion_udp"' in udp_header
assert "cfg.registerVar(nextionEnabledVar_)" not in module
assert "cfg.registerVar(remoteUdpEnabledVar_)" not in module
assert 'ConfigPersistence::Runtime, sizeof(transportText_)' in module_header
assert "transportVar_.readOnly = true;" in module
assert "nextionEnabledVar_" not in module_header
assert "remoteUdpEnabledVar_" not in module_header
assert "cfgData_.nextionEnabled" not in module
assert "cfgData_.remoteUdpEnabled" not in module
assert "bool bootTransportSelected_ = false;" in module_header
assert "if (bootTransportSelected_) return;" in module
assert "selectBootTransport_();" in module
assert "nextion_.hasDisplayIdentity() || nextion_.hasDisplayVersion()" in module
assert "nextion_.detectDisplayIdentity(350U, true)" in module
assert "nextion_.detectDisplayVersion(300U, true)" in module
assert "HmiBootTransport::LocalUart:" in module
assert "HmiBootTransport::RemoteUdp:" in module
assert "nextion_.end();" in module
assert "driver_ = static_cast<IHmiDriver*>(&remoteUdp_);" in module
assert "remoteUdpServer_->isDisplayOnline()" in module
assert 'snprintf(transportText_, sizeof(transportText_), "%s",' in module
assert '"local" :' in module and '"remote" : "none"' in module
assert "if (driver_ == static_cast<const IHmiDriver*>(&remoteUdp_))" in module
assert "getActiveDisplayIdentity_" in module
assert "copyAuthenticatedRemoteIp" in udp
assert "UnpairedListenPeriodMs" in udp
assert "lastUnpairedListenMs_" in udp
assert "if (!displayOnline_)" in udp
client = (ROOT / "NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp").read_text(encoding="utf-8")
assert "sendHello_(nowMs)" in client and "if (!linked_)" in client
assert "sendHello_(nowMs, true)" in client
assert "if (!wifiConnected_())" in client
assert 'case HmiUdpMsgType::Hello:' in udp
assert "fullRefreshRequested_ = true;" in udp

def function(name: str, next_name: str) -> str:
    start = module.index(f"bool HMIModule::{name}(")
    end = module.index(f"bool HMIModule::{next_name}(", start + 5)
    return module[start:end]

# Legacy persistent flags are no longer used as the choice or as OTA routing.
status = function("getRemoteDisplayStatus_", "getActiveDisplayIdentity_")
identity = function("getActiveDisplayIdentity_", "getRemoteDisplayIp_")
firmware = module[module.index("bool HMIModule::getRemoteDisplayFirmwareVersion_("):
                  module.index("void HMIModule::updateNextionMotionWake_(")]
assert "cfgData_.remoteUdpEnabled" not in status + identity + firmware
assert "driver_" in status + identity + firmware

# This is a startup decision only; no config change, network loss or UDP
# heartbeat can call back into selection.
assert module.count("selectBootTransport_();") == 1
assert module.index("selectBootTransport_();") > module.index("void HMIModule::loop()")
assert "selectBootTransport_();" not in module[
    module.index("void HMIModule::handleEvent_("):
    module.index("bool HMIModule::isDisplaySleeping_")]

source = r"""
#include "src/Modules/HMIModule/HmiBootTransport.h"
static_assert(selectHmiBootTransport(true, true, true) == HmiBootTransport::LocalUart,
              "local Nextion must win even if RemoteDisplay is available");
static_assert(selectHmiBootTransport(true, true, false) == HmiBootTransport::RemoteUdp,
              "no local response => remote UDP selected");
static_assert(selectHmiBootTransport(true, false, false) == HmiBootTransport::RemoteUdp,
              "no local UART pins => remote UDP selected");
static_assert(selectHmiBootTransport(true, false, true) == HmiBootTransport::RemoteUdp,
              "blocked UART cannot be used even if forced detected");
static_assert(selectHmiBootTransport(false, true, true) == HmiBootTransport::Disabled,
              "both legacy output controls OFF must keep output disabled");
static_assert(selectHmiBootTransport(false, true, false) == HmiBootTransport::Disabled,
              "no output permission => no screen");
int main() { return 0; }
"""
with tempfile.TemporaryDirectory(prefix="flowio-hmi-boot-") as directory:
    work = Path(directory)
    source_path = work / "boot_policy.cpp"
    binary = work / "boot_policy"
    source_path.write_text(source, encoding="utf-8")
    subprocess.run(
        ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
         "-I", str(ROOT), str(source_path), "-o", str(binary)], check=True
    )
    subprocess.run([str(binary)], check=True)

print("PASS: local UART wins; absent/blocked UART selects remote; disabled remains disabled")
print("PASS: boot-only decision, OTA identity/status follow active driver, UDP hello remains authenticated")
