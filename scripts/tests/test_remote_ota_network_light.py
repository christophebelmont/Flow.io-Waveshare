#!/usr/bin/env python3
"""Low-overhead RemoteDisplay OTA integration regression gate."""
from __future__ import annotations

import json
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
controller = (ROOT / "data/webinterface/app.js").read_text(encoding="utf-8")
remote = (ROOT / "NextionRemoteDisplay/data/webinterface/light.js").read_text(encoding="utf-8")
controller_hmi = (ROOT / "src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.cpp").read_text(encoding="utf-8")
remote_http = (ROOT / "NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp").read_text(encoding="utf-8")

assert ".filter((def) => def.key !== 'remote-display' || remoteNextionEnabled)" in controller
assert "const latest = portalUrl ? verifiedRemoteFirmwareEntry(manifest, manifestUrl) : null;" in controller
assert "const current = portalUrl" in controller
assert "key: 'remote-display'" in controller
assert "remoteNextionEnabled && remoteNextionConnected" in controller
assert "verifiedRemoteFirmwareEntry(manifest, manifestUrl)" in controller
assert "frame.style.position = 'absolute'" in controller
assert "frame.setAttribute('loading', 'eager')" in controller
assert "function handleRemoteOtaHandshakeTimeout(monitor)" in controller
assert "monitor.handshakeTimer = null;" in controller
assert "handleRemoteOtaHandshakeTimeout(pendingMonitor)" in controller
assert "monitor.handshakeFailed" in controller
assert "phase === 'ready' && monitor.downloadStarted" in controller
assert "updates.remote.waitingForBridge" in controller
assert "updates.remote.legacyDetected" in controller
assert "updates.remote.peerLost" in controller
assert "if (mode === 'nextion') panel.appendChild(fallback)" in controller
assert "monitor.frame.contentWindow.postMessage({" in controller
assert "remoteOtaFirmwareDigest(firmware)" in controller
assert "digest !== String(release.artifact.sha256)" in controller
assert 'data.command !== "upload-file"' in remote
assert "trustedFlowioParent()" in remote
assert 'paired_flowio_ip' in remote_http
assert "remoteAutoUploadStarted" in remote
assert "auto_upload_v1: flowioOtaMode" in remote
assert "mode: 'no-cors'" in controller
assert "const uploadTimeout = setTimeout(() => controller.abort(), 120000);" in controller
assert "monitor.finished = true;" in controller
assert "!remoteOtaMonitor.finished" in controller
assert "migrateLegacyRemoteFirmware(monitor, release, firmware)" in controller
assert "reported && compareFirmwareVersions(reported, expected) === 0" in controller
assert "remoteNextionIp = remoteNextionEnabled && remoteNextionConnected" in controller
assert "remoteDisplayOtaUrl(remoteNextionIp)" in controller
assert "window.addEventListener('message', onRemoteOtaProgressMessage)" in controller
assert "event.source !== monitor.frame.contentWindow" in controller
assert "event.origin !== monitor.origin" in controller
assert "data.channel !== monitor.channel" in controller
assert "flowio_ota_embed" in controller and "frame.src = target.href" in controller
assert "remotePortalUrl" in controller
assert "options.endpoint" in remote and 'endpoint: "/api/system/firmware"' in remote
assert 'request.setRequestHeader("Content-Type", "application/octet-stream")' in remote
assert "request.upload.onprogress = (event) =>" in remote
assert "event.loaded, event.total" in remote
assert 'relayRemoteOta("upload", event.loaded, event.total)' in remote
assert "progress.value = Math.floor((event.loaded / event.total) * 100)" in remote
assert 'window.parent.postMessage({' in remote
assert "}, origin.origin);" in remote
assert "if (ui.isDisplay && !webSerial.started && !flowioOtaEmbedded)" in remote
assert 'return; // No Wi-Fi credentials fetch, scan, or WebSerial in OTA embed mode.' in remote
assert "await remoteOtaSleep(attempt === 0 ? 3500 : 5000)" in remote
assert "bootId !== previousBootId" in remote
assert "if (reportToFlowio)" in remote
assert 'relayRemoteOta("accepted")' in remote
assert 'relayRemoteOta("reconnect")' in remote
assert "request.timeout = 650000" in remote
assert "UploadIdleTimeoutMs = 30000U" in remote_http
assert "UploadTotalTimeoutMs = 600000U" in remote_http
assert '"boot_id":%lu' in remote_http.replace('\\\"', '"')
assert "authenticatedRemoteIp_ = sourceIp" in controller_hmi
assert "remoteIp_[i] != authenticatedRemoteIp_[i]" in controller_hmi
assert '"remote_nextion_ip"' in (ROOT / "src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp").read_text(encoding="utf-8")

for language in ("fr", "en"):
    data = json.loads((ROOT / f"data/webinterface/i18n/{language}.json").read_text(encoding="utf-8"))
    for name in ("open", "uploading", "accepted", "reconnect", "complete", "unverified",
                 "note", "update", "noManifest", "downloading", "hash", "sending", "downloadFailed",
                 "legacyTransfer", "legacyReboot", "legacyConfirmed", "legacyUnverified",
                 "waitingForBridge", "legacyDetected", "peerLost", "legacyUncertain"):
        assert data["translations"][f"updates.remote.{name}"], (language, name)

node = shutil.which("node")
assert node, "Node.js is required to validate OTA browser code"
for script in ("data/webinterface/app.js", "NextionRemoteDisplay/data/webinterface/light.js"):
    subprocess.run([node, "--check", str(ROOT / script)], check=True)
js_test = ROOT / "scripts/tests/test_remote_ota_browser.js"
subprocess.run([node, str(js_test)], check=True)

print("PASS: direct remote-IP OTA, local progress channel, no polling during upload,")
print("      bounded post-reboot HTTP probes, timeout tolerance, origin and peer guards")
