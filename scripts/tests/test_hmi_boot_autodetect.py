#!/usr/bin/env python3
"""Boot-only explicit HMI transport selection regression (host and source contracts).
No automatic hardware-based choice or hot switching. An explicitly selected,
offline RemoteDisplay can reconnect normally.
"""
from pathlib import Path
import subprocess
import json
import tempfile

ROOT = Path(__file__).resolve().parents[2]
header = ROOT / "src/Modules/HMIModule/HmiBootTransport.h"
module = (ROOT / "src/Modules/HMIModule/HMIModule.cpp").read_text(encoding="utf-8")
module_header = (ROOT / "src/Modules/HMIModule/HMIModule.h").read_text(encoding="utf-8")
udp = (ROOT / "src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.cpp").read_text(encoding="utf-8")

assert header.is_file()
assert '"transport", "hmi/nextion"' in module_header
assert 'NVS_KEY(NvsKeys::Hmi::NextionTransport), "transport", "hmi/nextion"' in module_header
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
assert "moduleName === 'hmi/nextion' && key === 'transport'" not in config_ui
assert "keys.unshift('transport')" in config_ui
assert 'strcmp(module, "hmi/nextion") == 0 && strcmp(key, "transport") == 0' not in nextion_menu
assert '"local|remote|none"' in module
assert '"token", "hmi/nextion"' in udp_header
assert "cfg.registerVar(nextionEnabledVar_)" not in module
assert "cfg.registerVar(remoteUdpEnabledVar_)" not in module
assert 'char nextionTransport[8] = "local";' in module_header
assert 'ConfigPersistence::Persistent, sizeof(cfgData_.nextionTransport)' in module_header
assert "transportVar_.readOnly = true;" not in module
assert "transportVar_.validateText" in module and "isHmiTransportValid(value)" in module
docs = json.loads((ROOT / "src/Modules/HMIModule/text/cfgdocs.fr.json").read_text())
assert docs["docs"]["hmi/nextion/transport"]["enum_set"] == "nextion_transport"
assert [v["value"] for v in docs["meta"]["enum_sets"]["nextion_transport"]] == ["local", "remote", "none"]
assert "nextionEnabledVar_" not in module_header
assert "remoteUdpEnabledVar_" not in module_header
assert "cfgData_.nextionEnabled" not in module
assert "cfgData_.remoteUdpEnabled" not in module
assert "bool bootTransportSelected_ = false;" in module_header
assert "if (bootTransportSelected_) return;" in module
assert "selectBootTransport_();" in module
assert "selectHmiBootTransport(cfgData_.nextionTransport)" in module
assert "if (choice == HmiBootTransport::LocalUart && uartUsable)" in module
assert "nextion_.detectDisplayIdentity(350U, true)" in module
assert "nextion_.detectDisplayVersion(300U, true)" in module
assert "HmiBootTransport::LocalUart:" in module
assert "HmiBootTransport::RemoteUdp:" in module
assert "driver_ = static_cast<IHmiDriver*>(&remoteUdp_);" in module
assert "remoteUdpServer_->isDisplayOnline()" in module
assert "hmiBootTransportName(bootTransport_)" in module
assert "bootTransport_ != HmiBootTransport::LocalUart" in module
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
assert "bootTransport_ == HmiBootTransport::RemoteUdp" in status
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
static_assert(selectHmiBootTransport("local") == HmiBootTransport::LocalUart);
static_assert(selectHmiBootTransport("remote") == HmiBootTransport::RemoteUdp);
static_assert(selectHmiBootTransport("none") == HmiBootTransport::Disabled);
static_assert(selectHmiBootTransport("") == HmiBootTransport::LocalUart);
static_assert(selectHmiBootTransport("auto") == HmiBootTransport::LocalUart);
static_assert(isHmiTransportValid("local") && isHmiTransportValid("remote") && isHmiTransportValid("none"));
static_assert(!isHmiTransportValid("") && !isHmiTransportValid("auto") && !isHmiTransportValid("LOCAL"));
static_assert(std::string_view(hmiBootTransportName(HmiBootTransport::LocalUart)) == "local");
static_assert(std::string_view(hmiBootTransportName(HmiBootTransport::RemoteUdp)) == "remote");
static_assert(std::string_view(hmiBootTransportName(HmiBootTransport::Disabled)) == "none");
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

print("PASS: persistent local/default, remote and none; no hardware-dependent failover")
print("PASS: boot-only decision, OTA identity/status follow active driver, UDP hello remains authenticated")

ordering = config_ui[config_ui.index("const keys = Object.keys(data).sort();", config_ui.index("function renderConfigFields")):
                     config_ui.index("// Put the RS485 mode first", config_ui.index("function renderConfigFields"))]
javascript = """
const assert = require('node:assert/strict');
function ordered(data, moduleName) {
""" + ordering + """
return keys;
}
assert.deepEqual(ordered({token: '', motion_io_id: 0, transport: 'local', sleep_timeout: 60, home_skin: 'origin'}, 'hmi/nextion'),
                 ['transport','home_skin','sleep_timeout','motion_io_id','token']);
assert.deepEqual(ordered({transport: 1, alpha: 2}, 'other'), ['alpha','transport']);
"""
subprocess.run(["node", "-e", javascript], check=True)
print("PASS: Transport Nextion first on Web, existing sleep/motion order preserved")
