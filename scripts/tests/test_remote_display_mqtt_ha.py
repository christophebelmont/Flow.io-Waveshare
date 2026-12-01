#!/usr/bin/env python3
"""Static, no-hardware guard for the paired RemoteDisplay runtime publications."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def read(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")

life = read("src/Modules/Network/MQTTModule/MQTTLifecycle.cpp")
producers = read("src/Modules/Network/MQTTModule/MQTTProducers.cpp")
mqtt_header = read("src/Modules/Network/MQTTModule/MQTTModule.h")
ha = read("src/Modules/Network/HAModule/HAModule.cpp")
board = read("src/Board/WaveshareBoard.h")
ui = read("data/webinterface/app.js")
web_test = read("scripts/tests/test_nextion_active_transport_browser.js")

topics = (
    "rt/remotedisplay/ip",
    "rt/remotedisplay/connected",
    "rt/remotedisplay/firmware_version",
    "rt/remotedisplay/nextion_version",
    "rt/nextion/firmware_version",
)
for topic in topics:
    assert f'"{topic}"' in life, f"missing runtime MQTT publisher: {topic}"
    assert f'"{topic}"' in producers, f"missing runtime MQTT callback: {topic}"
    assert f'"{topic}"' in ha, f"missing HA discovery: {topic}"

assert "kRemotePollMs = 3000U" in life
assert 'kRemotePollMs, 1, true,' in life, "runtime values must be retained"
assert "getRemoteDisplayStatus" in producers
# Boot-selected transport is a stable diagnostic regardless of remote online state.
assert '"rt/nextion/transport"' in life
assert '"rt/nextion/transport"' in producers
assert '"rt/nextion/transport"' in ha
assert "RemoteField::Transport" in producers
assert "buildHmiTransport_" in producers
assert "getDisplayTransport" in producers
assert "getDisplayTransport" in read("src/Core/Services/IHmi.h")
assert '"nextion_transport"' in ha
assert "hmiPublishedTransport_[0] = '\\0';" in life
assert "hmiPendingTransport_[0] = '\\0';" in life

assert "getRemoteDisplayIp" in producers
assert "getRemoteDisplayFirmwareVersion" in producers
assert "getDisplayVersion" in producers, "Nextion TFT version must come from the HMI service"
assert "RemoteField::ActiveNextionVersion" in producers
assert "buildActiveNextionVersion_" in producers
assert "activeNextionVersion[0] ? activeNextionVersion : \"-\"" in producers
assert 'strcmp(topic, "rt/nextion/firmware_version") == 0' in producers
assert "hmiPublishedNextionVersion_" in mqtt_header
assert "hmiPendingNextionVersion_" in mqtt_header
assert "hmiPublishedNextionVersion_[0] = '\\0';" in life, "broker reconnect must re-publish selected Nextion version"
assert "hmiPendingNextionVersion_[0] = '\\0';" in life
assert '"nextion_firmware_version"' in ha
assert '"Version firmware Nextion"' in ha
assert 'rt/nextion/firmware_version' in ha
assert "getDisplayVersion_" in read("src/Modules/HMIModule/HMIModule.cpp")
assert "(!remoteUdpServer_ || !remoteUdpServer_->isDisplayOnline())" in read("src/Modules/HMIModule/HMIModule.cpp")
assert "if (active && hmiSvc_->getDisplayVersion)" in producers, "never publish local or stale remote TFT version while offline"
assert 'value = active ? ip : "-"' in producers
assert 'value = active ? "True" : "False"' in producers
assert 'value = active && version[0] ? version : "-"' in producers
assert 'value = active && nextionVersion[0] ? nextionVersion : "-"' in producers, "unknown/offline TFT version must be unavailable"
assert "RemoteField::NextionVersion" in producers
assert "buildRemoteDisplayNextionVersion_" in producers
assert "strcmp(value, previous) == 0" in producers, "do not republish unchanged values"
assert "onStatusPublishedStatic_" in life
assert "onStatusPublished_" in producers
assert "remotePublishedIp_[0] = '\\0';" in life, "reconnect must refresh retained state"
assert "remotePendingIp_" in mqtt_header
assert "remotePublishedNextionVersion_" in mqtt_header
assert "remotePendingNextionVersion_" in mqtt_header
assert "remotePublishedNextionVersion_[0] = '\\0';" in life, "broker reconnect must re-publish retained nextion version"
assert "maxPublishers" in board and "kWaveshareESP32S3MqttCapacity{8192, 8, 12," in board

for name in ("remotedisplay_ip", "remotedisplay_firmware_version",
             "remotedisplay_nextion_version", "remotedisplay_connected"):
    assert f'"{name}"' in ha
assert "value not in ['-', '', 'unavailable']" in ha, "IP and both versions must go unavailable"
assert '"connectivity", "diagnostic"' in ha

# The OTA feature must remain visible and safe, as requested by the user.
assert "key: 'nextion'" in ui
assert "key: 'remote-display'" in ui
assert ".filter((def) => def.key !== 'remote-display' || remoteNextionEnabled)" in ui
assert "const latest = portalUrl ? verifiedRemoteFirmwareEntry(manifest, manifestUrl) : null;" in ui
assert "const current = portalUrl" in ui, "offline firmware details must not leak"
assert "openRemoteDisplayOtaMonitor(row.remotePortalUrl" in ui
assert "openRemoteDisplayOtaMonitor(row.remoteNextionPortal" in ui
assert "offline ESP32 release must not be shown" in web_test

print("PASS: MQTT retained runtime topics (including remote TFT version), HA discovery, and OTA visible")
