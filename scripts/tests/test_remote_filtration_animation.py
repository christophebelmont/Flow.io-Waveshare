#!/usr/bin/env python3
"""Offline regression checks for Nextion motor animation over UDP v7.

No hardware or additional traffic is needed. Run from repository root:
    python3 scripts/tests/test_remote_filtration_animation.py
"""
from pathlib import Path
import re
import tomllib

ROOT = Path(__file__).resolve().parents[2]

def read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")

def event(source: str, name: str) -> str:
    match = re.search(r"(?ms)^on " + re.escape(name) + r":\n(.*?)(?=^on |\Z)", source)
    assert match, f"missing Nextion event {name}"
    return match.group(1)

server = read("src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.cpp")
client = read("NextionRemoteDisplay/src/Modules/FlowConnectDisplay/"
              "FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp")
remote_driver = read("NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp")

# Flow.io already queues ACK-required state packets and retries until an ACK.
# Avoid changing the UDP wire format or doubling the packets.
send = server.split("bool HmiUdpServerModule::sendHomeStateBits(", 1)[1].split(
    "bool HmiUdpServerModule::sendHomeAlarmBits(", 1)[0]
assert "HMI_UDP_FLAG_ACK_REQUIRED" in send
assert "return enqueueReliable_(type, payload, payloadLen);" in server
assert "serviceReliableTx_(nowMs)" in server
assert "queued.type == type" in server, "state coalescing must remain"

# The receiver must not ACK before the Nextion UART write has succeeded.
handler = client.split("void FlowConnectDisplayUdpClientModule::handlePacket_(", 1)[1]
head = handler.split("switch (msgType)", 1)[0]
assert "msgType != HmiUdpMsgType::HomeStateBits" in head
state = handler.split("case HmiUdpMsgType::HomeStateBits:", 1)[1].split(
    "case HmiUdpMsgType::HomeAlarmBits:", 1)[0]
assert "const bool applied = nextion_.publishHomeStateBits(displayBits);" in state
assert "if (!applied)" in state and "break;" in state.split("if (!applied)", 1)[1]
assert state.index("const bool applied") < state.index("(void)sendAck_(header.seq);", state.index("const bool applied"))
assert "configPageActive_ || nextion_.isConfigPage()" in state
assert 'requestFullRefresh_("nextion-home", true)' in client
assert 'requestFullRefresh_("nextion-wake", true)' in client

# Physical filtration is bit zero, unchanged on both sides.
assert "HMI_HOME_STATE_FILTER_PUMP_ON" in read("src/Modules/HMIModule/HMIModule.cpp")
assert 'StateBits = "globals.vaStates"' in remote_driver

small = read("nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/pages/pageHome.nx")
small_page = tomllib.loads(read(
    "nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/pages/pageHome.page.toml"))
small_components = {c["name"]: c for c in small_page["component"]}
assert small_components["tmAnim"]["tim"] == 50
# The native page timer is enabled by its default attribute on every entry.
small_defaults = tomllib.loads(read(
    "nextion/releases/7.0.0/FlowIO_Nextion_NX4832K035_011-7.0.0/source/defaults.toml"))
assert small_components["tmAnim"].get("en", small_defaults["timer"]["attributes"]["en"]) == 1
assert "tmAnim.en=0" not in small
assert "temp1=globals.vaStates.val>>0" in event(small, "tmAnim.timer")
assert "temp1=temp1&1" in event(small, "tmAnim.timer")
assert "temp=0" in event(small, "tmAnim.timer"), "filtration OFF must stop motor"

wide = read("nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/pages/pageHome.nx")
wide_page = tomllib.loads(read(
    "nextion/releases/7.0.0/FlowIO_Nextion_NX8048P050_011-7.0.0/source/pages/pageHome.page.toml"))
wide_components = {c["name"]: c for c in wide_page["component"]}
assert wide_components["tmPropeller"]["tim"] == 50
assert "click bUpdateBt,1" in event(wide, "pageHome.loadend")
refresh = event(wide, "bUpdateBt.down")
# The published HMI invalidates its state cache on page entry, so an
# unchanged physical state still rearms the native timer after navigation.
assert "vaPrevStates.val=-1" in event(wide, "pageHome.load")
assert "tmPropeller.en=sys1" in refresh
assert refresh.index("if(globals.vaStates.val!=vaPrevStates.val)") < refresh.index(
    "tmPropeller.en=sys1")
assert refresh.count("tmPropeller.en=sys1") == 1, "do not reset timer every 200ms"
assert "sys1=sys1%2" in refresh
assert "varPROP00+=1" in event(wide, "tmPropeller.timer")

# The 5/7-inch HMI is shared; its two model-specific TFTs are still compiled
# independently, while the 3.5-inch file is unaffected.
builder = read("nextion/scripts/build_nextion_800x480.py")
assert "NX8048P050_011" in builder and "NX8048P070_011" in builder
assert "sendDisplayIdentity_()" in client
assert "parseNextionDisplayModel(report->model, identity)" in server
assert "IdentityProbeRetryMs" in client
assert "lastIdentityProbeMs_" in client
assert "if (nextion_.detectDisplayIdentity(0U, forceIdentityCheck))" in client
assert "serviceIdentityReport_(nowMs)" in client
identity = client.split("bool FlowConnectDisplayUdpClientModule::sendDisplayIdentity_()", 1)[1].split("void FlowConnectDisplayUdpClientModule::serviceIdentityReport_", 1)[0]
assert "verifiedIdentity_.read(physical)" in identity
assert "HMI_UDP_FLAG_ACK_REQUIRED" in identity
assert "identityReportPending_ = true" in identity
remote_header = read("NextionRemoteDisplay/src/Modules/FlowConnectDisplay/"
                     "FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.h")
assert "IdentityProbeRetryMs = 5000U" in remote_header
assert "uint32_t lastIdentityProbeMs_ = 0;" in remote_header

print("PASS: UDP HomeStateBits ACK after UART apply, retransmit on failed write")
print("PASS: reconnect/wake Home refresh; 3.5 and 5/7-inch motor timers re-arm")
print("PASS: filtration bit 0, model detection and Nextion v7 wire contract unchanged")
