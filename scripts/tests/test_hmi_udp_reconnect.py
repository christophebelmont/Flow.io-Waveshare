#!/usr/bin/env python3
"""Static regression checks for quick UDP rediscovery, including Nextion sleep."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
def src(path):
    return (root / path).read_text(encoding="utf-8")

timing = src("shared/hmi/HmiUdpTiming.h")
for name, value in (("HelloPeriodMs", 500), ("PingPeriodMs", 1000), ("LinkTimeoutMs", 4000)):
    assert re.search(rf"\b{name}\s*=\s*{value}U;", timing), name

flow_h = src("src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.h")
remote_h = src("NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.h")
flow = src("src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.cpp")
remote = src("NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp")
for name in ("OfflineTimeoutMs", "SleepOfflineTimeoutMs"):
    assert re.search(rf"{name}\s*=\s*HmiUdpTiming::LinkTimeoutMs", flow_h), name
for name, common in (("HelloPeriodMs", "HelloPeriodMs"), ("SleepHelloPeriodMs", "HelloPeriodMs"),
                     ("PingPeriodMs", "PingPeriodMs"), ("SleepPingPeriodMs", "PingPeriodMs"),
                     ("LinkTimeoutMs", "LinkTimeoutMs"), ("SleepLinkTimeoutMs", "LinkTimeoutMs")):
    assert re.search(rf"{name}\s*=\s*HmiUdpTiming::{common}", remote_h), name

assert 'markDisplayOffline_("network-offline", true)' in flow
assert 'udp_.stop();' in remote and 'started_ = false;' in remote
assert "lastHelloMs_ = discoveryStartedMs_ - HelloPeriodMs;" in remote
assert "lastHelloMs_ = millis() - HelloPeriodMs;" in remote
# The TFT uploader owns the UART mutex, but UDP keepalives must still run.
assert 'xSemaphoreTake(nextionMutex_, pdMS_TO_TICKS(20))' in remote
assert 'if (started_ && linked_ && wifiConnected_()) sendPing_(millis());' in remote
assert 'sendPing_(nowMs, SleepPingPeriodMs)' in remote
assert 'sendHello_(nowMs, true)' in remote
assert 'if (nextionSleeping)' in remote
assert 'serviceIdentityReport_(nowMs);' in remote
assert 'IdentityAckRetryMs = 2500U' in remote_h
assert 'header.ack == identityPendingSeq_' in remote
assert 'HMI_UDP_FLAG_ACK_REQUIRED' in remote
print("PASS: synchronized 0.5 s discovery / 1 s heartbeat / 4 s lease")
print("PASS: Nextion sleep, Wi-Fi rebind and TFT OTA heartbeat safeguards")
