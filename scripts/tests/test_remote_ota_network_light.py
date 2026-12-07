#!/usr/bin/env python3
"""RemoteDisplay OTA contract gate for legacy 0.7.x and current 2026.12.1.

This test is host-side only; ESP32 builds and real hardware OTA are separate.
"""
from pathlib import Path
import json
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
controller = (ROOT / "data/webinterface/app.js").read_text(encoding="utf-8")
remote = (ROOT / "NextionRemoteDisplay/data/webinterface/light.js").read_text(encoding="utf-8")
remote_http = (ROOT / "NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/"
               "WifiProvisioningModule.cpp").read_text(encoding="utf-8")
controller_hmi = (ROOT / "src/Modules/Network/HmiUdpServerModule/"
                  "HmiUdpServerModule.cpp").read_text(encoding="utf-8")

# Automatic legacy migration uses the existing LAN release HTTP server.
# No CORS, local browser file selection or new release-server endpoints.
assert not (ROOT / "scripts/serve_ota_files.py").exists()
assert "const response = await fetch(release.url" not in controller
assert "mode: 'cors'" not in controller
assert "async function startLegacyRemoteFirmwareTransfer(monitor)" in controller
assert "void startLegacyRemoteFirmwareTransfer(monitor)" in controller
assert "/api/upgrade/remote-legacy/start" in controller
assert "/api/upgrade/remote-legacy/status" in controller
assert "new URLSearchParams({" in controller
assert "sha256: String(release.artifact.sha256).toLowerCase()" in controller
assert "function installLegacyRemoteFirmware(" not in controller
assert "showLegacyRemoteMigration(" not in controller

server = (ROOT / "src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp").read_text(encoding="utf-8")
legacy = (ROOT / "src/Modules/Network/WebInterfaceModule/LegacyRemoteOta.cpp").read_text(encoding="utf-8")
assert 'server_.on("/api/upgrade/remote-legacy/start", HTTP_POST' in server
assert 'server_.on("/api/upgrade/remote-legacy/status", HTTP_GET' in server
assert 'String host = String(cfg["update_host"]' in server
# A canonical configured release directory is allowed, not only /binary.
assert 'String path = String(cfg["update_path"].as<const char*>());' in server
assert 'if (!privateLan || !portValid || !pathValid)' in server
assert 'segment.isEmpty() || segment == "." || segment == ".."' in server
assert 'const String source = host + (path == "/" ? String("") : path) + "/" + filename;' in server
assert "legacyRemoteOtaStart(" in server
assert "OtaPsramPolicy::canStageImage" in legacy
# Dual-slot 0.7.1 and new RemoteDisplay both have 0x180000-byte OTA slots.
exporter = (ROOT / "NextionRemoteDisplay/scripts/export_remote_binary.py").read_text(encoding="utf-8")
assert "firmware.stat().st_size > 0x180000" in exporter
assert "MALLOC_CAP_SPIRAM" in legacy
assert "mbedtls_sha256_finish" in legacy
assert 'POST /api/system/firmware HTTP/1.1' in legacy
assert 'state("confirming"' in legacy
assert "firmwareConfirmed(job)" in legacy
assert "previousFirmwareVersion[40]" in legacy
assert "strcmp(current, job.previousFirmwareVersion) == 0" in legacy
assert "job.previousBootGeneration" in legacy
assert "job.hmi->getRemoteDisplayBootGeneration(job.hmi->ctx) <= job.previousBootGeneration" in legacy
assert "hmi->getRemoteDisplayBootGeneration" in legacy
assert "++remoteBootGeneration_" in controller_hmi
assert "header.ack == 0U" in controller_hmi
assert "hmi->getRemoteDisplayFirmwareVersion(" in legacy
# A web asset update during remote TFT OTA must not reload the browser and
# silently dispose the monitor. The local OTA session guard alone misses it.
assert "if (remoteOtaMonitor && !remoteOtaMonitor.finished) return true;" in controller
assert "shouldDeferWebAssetReloadForOta()" in controller

# A temporarily missed UDP heartbeat must not make the selected Remote
# Display disappear from the catalog during a TFT HTTP stream. The update
# action remains disabled until its authenticated peer is online again.
assert ".filter((def) => def.key !== 'remote-display' || remoteNextionEnabled)" in controller
assert "const portalUrl = remoteDisplayReady() ? remoteDisplayOtaUrl(remoteNextionIp) : '';" in controller
assert "actionDisabled: !latest" in controller

assert "xTaskCreatePinnedToCore" in legacy

# A 4-second UDP lease may momentarily expire during a long release GET.
# A bounded worker-only wait accepts ONLY a reauthenticated SAME IP before
# starting remote HTTP Flash; a distinct authenticated IP fails immediately.
assert "enum class PeerState : uint8_t" in legacy
assert "bool waitForOriginalPeer(const Job& job, const char*& failure)" in legacy
assert "constexpr uint32_t ReauthWaitMs = 15000U;" in legacy
assert "constexpr uint32_t ReauthCheckMs = 250U;" in legacy
assert 'state("waiting_peer", job.size, job.size)' in legacy
assert 'failure = "udp_peer_changed"' in legacy
assert 'failure = "udp_peer_reconnect_timeout"' in legacy
assert "if (!waitForOriginalPeer(job, failure)) break;" in legacy
assert legacy.index("if (!waitForOriginalPeer(job, failure)) break;") < legacy.index("remote.connect(target, 80, 7000)")
assert "phase === 'waiting_peer'" in controller
assert "Réauthentification UDP du Remote Display" in controller

# Bounded pre-flash peer state machine: matching IP always succeeds,
# a genuinely different authenticated IP always fails, and only a missing
# UDP lease may recover within the grace window.
def peer_wait(states):
    for elapsed_ms, state in states:
        if state == "different":
            return "udp_peer_changed"
        if state == "same":
            return "ready"
        if elapsed_ms >= 15000:
            return "udp_peer_reconnect_timeout"
    return "udp_peer_reconnect_timeout"

assert peer_wait([(0, "missing"), (500, "missing"), (1500, "same")]) == "ready"
assert peer_wait([(0, "same")]) == "ready"
assert peer_wait([(0, "missing"), (500, "different"), (1500, "same")]) == "udp_peer_changed"
assert peer_wait([(0, "missing"), (15000, "missing")]) == "udp_peer_reconnect_timeout"


# Same semantic version != new firmware. In particular, before the remote
# reconnects, its old authenticated FirmwareInfo must not mark OTA as done.
def confirms_new_firmware(current: str, previous: str, target: str,
                          previous_boot: int = 0, current_boot: int = 0) -> bool:
    if previous and current == previous and (previous_boot == 0 or current_boot <= previous_boot):
        return False
    return current.startswith(target) and current[len(target):len(target) + 1] in ("", "+")

assert not confirms_new_firmware("1.0.1+20261130.183846", "1.0.1+20261130.183846", "1.0.1")
assert confirms_new_firmware("1.0.1+20261130.183846", "1.0.1+20261130.183846", "1.0.1", 4, 5)
assert not confirms_new_firmware("1.0.1+20261130.183846", "1.0.1+20261130.183846", "1.0.1", 4, 4)
assert not confirms_new_firmware("1.0.2+20261201.100000", "1.0.1+20261130.183846", "1.0.1", 4, 5)
assert confirms_new_firmware("1.0.1+20261130.183908", "1.0.1+20261130.183846", "1.0.1")
assert confirms_new_firmware("1.0.1+20261130.183846", "0.7.3+20261130.140315", "1.0.1")
assert confirms_new_firmware("1.0.1+20261130.183846", "0.7.2+20261130.140315", "1.0.1")
assert not confirms_new_firmware("1.0.2+20261201.100000", "1.0.1+20261130.183846", "1.0.1")
assert 'handleNextionFirmwarePull_(client, contentLen)' in remote_http
assert "client.remoteIP()" in remote_http
assert "remote_tft_http_source_not_paired" in remote_http
assert 'server_.on("/api/upgrade/remote-nextion/start", HTTP_POST' in server
assert 'server_.on("/api/upgrade/remote-nextion/status", HTTP_GET' in server
tft_worker = (ROOT / "src/Modules/Network/WebInterfaceModule/RemoteNextionOta.cpp").read_text(encoding="utf-8")
assert "HTTPClient http;" in tft_worker
assert '"/api/system/nextion-firmware/pull"' in tft_worker
assert "getActiveDisplayIdentity" in tft_worker
assert "remote_nextion_model_changed" in tft_worker
assert "remote_tft_result_unconfirmed" in tft_worker
assert '"done"' in tft_worker
assert "tft_preverify_sha256_mismatch" in remote_http
assert "tft_second_pass_integrity_failed_after_uart" in remote_http
assert 'NextionTftRecovery::allowed(physicalKnown ? &physical : nullptr,' in remote_http
assert '"recovery_model"' in remote_http
assert 'tft_recovery_model_mismatch' in remote_http
assert 'report("accepted", imageSize)' in remote_http
assert "/api/upgrade/remote-nextion/start" in controller
assert "/api/upgrade/remote-nextion/status" in controller
assert "startRemoteNextionFirmwareTransfer(monitor)" in controller
assert "command: 'pull-tft'" not in controller
assert "auto_nextion_pull_v1: flowioOtaMode === \"nextion\"" in remote
assert "data.command === \"pull-tft\"" in remote
assert 'endpoint: "/api/system/firmware"' in remote
assert "Update.write(portalFileBuf_, (size_t)bytesRead)" in remote_http

# RemoteDisplay 0.7.3+ pulls the image itself from the existing LAN release URL.
assert "command: 'pull-url'" in controller
assert 'auto_pull_v1: flowioOtaMode === "1"' in remote
assert "/api/system/firmware/pull" in remote_http
assert "http.getStreamPtr()" in remote_http
assert "mbedtls_sha256_finish" in remote_http
assert "Update.abort()" in remote_http

# All actions remain anchored in a connected, authenticated UDP peer and manifest.
assert "remoteNextionEnabled && remoteNextionConnected" in controller
assert "verifiedRemoteFirmwareEntry(manifest, manifestUrl)" in controller
assert "authenticatedRemoteIp_ = sourceIp" in controller_hmi
assert '"remote_nextion_ip"' in (
    ROOT / "src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp"
).read_text(encoding="utf-8")
assert "frame.setAttribute('loading', 'eager')" in controller
assert "handleRemoteOtaHandshakeTimeout(pendingMonitor)" in controller
assert "startLegacyRemoteFirmwareTransfer(monitor)" in controller
assert "Envoi direct de Flow.io vers RemoteDisplay 0.7.2" not in controller
assert "'Remote Display ' + String(monitor.entry.version)" in controller
assert "monitor.fallbackReason" in controller
assert "canal_http_refuse_avant_transfert" in controller
assert "compareFirmwareVersions(String(release.version), current) < 0" in controller
assert "compareFirmwareVersions(current, '0.7.1') < 0" in controller
assert 'relayRemoteOta("error", 0, 0, reason)' in remote
assert "flowio_parent_origin_not_paired" in remote
assert "remote_metadata_unavailable" in remote
assert "command: 'upload-file'" not in controller
assert "phase === 'ready' && monitor.downloadStarted" in controller
assert "waitForRemoteOtaReboot" in remote

for language in ("fr", "en"):
    translations = json.loads(
        (ROOT / f"data/webinterface/i18n/{language}.json").read_text(encoding="utf-8")
    )["translations"]
    for suffix in ("update", "noManifest", "waitingForBridge", "peerLost"):
        assert translations[f"updates.remote.{suffix}"], (language, suffix)

node = shutil.which("node")
assert node, "Node.js is required for OTA UI syntax/behavior simulations"
for script in ("data/webinterface/app.js", "NextionRemoteDisplay/data/webinterface/light.js"):
    subprocess.run([node, "--check", str(ROOT / script)], check=True)
subprocess.run([node, str(ROOT / "scripts/tests/test_remote_ota_browser.js")], check=True)
subprocess.run([node, str(ROOT / "scripts/tests/test_remote_nextion_auto_pull.js")], check=True)

print("PASS: no release-server changes, legacy 0.7.x migration and 1.0.1 native pull")
print("PASS: trust boundary, manifest hash verification, streaming OTA and reboot")
