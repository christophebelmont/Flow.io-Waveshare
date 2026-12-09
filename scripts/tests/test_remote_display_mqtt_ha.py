#!/usr/bin/env python3
"""No-hardware contract: unified Nextion MQTT/HA states and retained migration.

Local and remote refer to the SAME TFT. The optional RemoteDisplay ESP32
firmware must never appear in the Nextion TFT firmware version field.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def read(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")

life = read("src/Modules/Network/MQTTModule/MQTTLifecycle.cpp")
producers = read("src/Modules/Network/MQTTModule/MQTTProducers.cpp")
mqtt_header = read("src/Modules/Network/MQTTModule/MQTTModule.h")
mqtt_transport = read("src/Modules/Network/MQTTModule/MQTTTransport.cpp")
ha = read("src/Modules/Network/HAModule/HAModule.cpp")
ha_header = read("src/Modules/Network/HAModule/HAModule.h")
hmi = read("src/Modules/HMIModule/HMIModule.cpp")
hmi_header = read("src/Modules/HMIModule/HMIModule.h")
hmi_service = read("src/Core/Services/IHmi.h")
board = read("src/Board/WaveshareBoard.h")
ui = read("data/webinterface/app.js")
web_test = read("scripts/tests/test_nextion_active_transport_browser.js")

topics = (
    "rt/nextion/transport",
    "rt/nextion/connected",
    "rt/nextion/firmware_version",
    "rt/nextion/remote/ip",
    "rt/nextion/remote/esp32_firmware_version",
)
for topic in topics:
    assert f'addRuntimePublisher("{topic}"' in life, f"missing runtime MQTT publisher: {topic}"
    assert f'"{topic}"' in producers, f"missing MQTT publication ACK handler: {topic}"
    assert f'"{topic}"' in ha, f"missing HA discovery: {topic}"
assert life.count('addRuntimePublisher("rt/nextion/') == len(topics)
assert 'kRemotePollMs = 3000U' in life
assert life.count('kRemotePollMs, 1, true,') >= len(topics)
assert 'addRuntimePublisher("rt/remotedisplay/' not in life, "never republish old retained values"

# Transport and screen state come from the HMI service without UART or HTTP
# polling by MQTT. The ESP32 firmware is not the Nextion TFT version.
assert 'getDisplayConnected' in hmi_service
assert 'getDisplayConnected_' in hmi and 'getDisplayConnected_' in hmi_header
assert 'remoteUdpServer_->hasDisplayVersion()' in hmi
assert 'driverReady_ && nextion_.hasDisplayVersion()' in hmi
assert 'getDisplayVersion' in producers
assert 'NextionField::ActiveNextionVersion' in producers
assert 'NextionField::Esp32Firmware' in producers
assert 'getRemoteDisplayFirmwareVersion' in producers
assert 'getRemoteDisplayIp' in producers
assert 'getRemoteDisplayStatus' in producers
assert 'hmiSvc_->getDisplayConnected(hmiSvc_->ctx)' in producers
assert 'value = valueBuf[0] ? valueBuf : "-"' in producers
assert 'value = hmiSvc_ && hmiSvc_->getDisplayConnected' in producers
assert 'getDisplayVersion_' in hmi
assert '(!remoteUdpServer_ || !remoteUdpServer_->isDisplayOnline())' in hmi
assert 'NextionField::Connected' in producers
assert 'strcmp(value, previous) == 0' in producers
assert 'hmiPublishedNextionVersion_' in mqtt_header
assert 'remotePublishedEsp32Firmware_' in mqtt_header

# Reconnect republishes every retained value; no ghost cached versions.
for field in ("remotePublishedIp_", "nextionPublishedConnected_",
              "remotePublishedEsp32Firmware_", "hmiPublishedTransport_",
              "hmiPublishedNextionVersion_"):
    assert f"{field}[0] = '\\0';" in life, field
assert "maxPublishers" in board and "kWaveshareESP32S3MqttCapacity{8192, 8, 12," in board

# MQTT retained deletion via four QoS1 empty-payload jobs, with ordinary
# dispatch retries. No IP scans and no new periodic network traffic.
old_topics = (
    "rt/remotedisplay/ip",
    "rt/remotedisplay/connected",
    "rt/remotedisplay/firmware_version",
    "rt/remotedisplay/nextion_version",
)
for topic in old_topics:
    assert f'"{topic}"' in producers, f"missing legacy tombstone: {topic}"
assert 'StatusMsgLegacyNextionBase = 8' in mqtt_header
assert 'LegacyNextionTopicCount = 4' in mqtt_header
assert 'i < LegacyNextionTopicCount' in life
assert 'legacyNextionCleanupPendingMask_.store(' in life
assert 'legacyNextionCleanupPendingMask_.fetch_and(' in producers
assert 'LegacyNextionRetryMs = 2000U' in mqtt_header
assert 'lastLegacyNextionCleanupAttemptMs_' in life
assert 'from the pending mask set in setState_(Connected)' in mqtt_transport
assert 'ctx.allowEmptyPayload = true;' in producers
assert 'ctx.payloadLen = 0U;' in producers
assert 'ctx.retain = true;' in producers
assert 'ctx.qos = 1U;' in producers

# Exactly five new HA entities and four tombstones for old discovery IDs.
for suffix in ("nextion_transport", "nextion_connected",
               "nextion_firmware_version", "nextion_remote_ip",
               "nextion_remote_esp32_firmware_version"):
    assert f'"{suffix}"' in ha, suffix
for old_id in ("remotedisplay_ip", "remotedisplay_firmware_version",
               "remotedisplay_nextion_version", "remotedisplay_connected"):
    assert f'{{"sensor", "{old_id}"}}' in ha or f'{{"binary_sensor", "{old_id}"}}' in ha
assert 'LegacyNextionDiscoveryCount = 4' in ha_header
assert 'buildLegacyNextionTombstone_' in ha
assert 'buildCtx.allowEmptyPayload = true;' in ha
assert 'buildCtx.payloadLen = 0U;' in ha
assert 'buildCtx.qos = 1U;' in ha
assert 'buildCtx.retain = true;' in ha
assert 'entityCount - LegacyNextionDiscoveryCount' in ha
assert 'buildLegacyNextionTombstone_(messageId - realCount' in ha
assert 'value not in [\'-\', \'\', \'unavailable\']' in ha
assert '"connectivity", "diagnostic"' in ha

# The OTA feature must remain visible and safe as before. MQTT migration does
# not change OTA routing or ESP32/TFT firmware validation.
assert "key: 'nextion'" in ui
assert "key: 'remote-display'" in ui
assert ".filter((def) => def.key !== 'remote-display' || remoteNextionEnabled)" in ui
assert "const latest = portalUrl ? verifiedRemoteFirmwareEntry(manifest, manifestUrl) : null;" in ui
assert "const current = portalUrl" in ui
assert "openRemoteDisplayOtaMonitor(row.remotePortalUrl" in ui
assert "openRemoteDisplayOtaMonitor(row.remoteNextionPortal" in ui
assert "offline RemoteDisplay stays visible but cannot flash the local UART or ESP32" in web_test

print("PASS: five unified rt/nextion MQTT/HA states, distinct ESP32/TFT versions")
print("PASS: four retained MQTT tombstones and four HA discovery deletions")
print("PASS: local/remote connected semantics, retained replay, OTA non-regression")
