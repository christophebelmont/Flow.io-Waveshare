#!/usr/bin/env python3
"""RemoteDisplay OTA contract gate for legacy 0.7.2 and native 0.7.3+.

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

# One existing external release server only; do not require new Python server/CORS.
assert not (ROOT / "scripts/serve_ota_files.py").exists()
assert "const response = await fetch(release.url" not in controller
assert "mode: 'cors'" not in controller
assert 'download.href = release.url;' in controller
assert "file.name !== release.artifact.path" in controller
assert "file.size !== Number(release.artifact.size)" in controller
assert "const bytes = await file.arrayBuffer()" in controller
assert "remoteOtaFirmwareDigest(bytes)" in controller
assert "actual !== String(release.artifact.sha256).toLowerCase()" in controller
assert "showLegacyRemoteMigration(monitor)" in controller
assert "monitor.bridgeSupported = data.auto_upload_v1 === true" in controller

# Original 0.7.2 has NO postMessage bridge. The PC validates a manually
# selected manifest file, then sends raw bytes through a no-CORS browser POST.
# The same legacy HTTP receiver writes 256-byte chunks.
assert "event.origin !== monitor.origin" in controller
assert "data.channel !== monitor.channel" in controller
assert 'auto_upload_v1: flowioOtaMode === "1"' in remote
assert "trustedFlowioParent()" in remote
assert 'endpoint: "/api/system/firmware"' in remote
assert "request.upload.onprogress = (event) =>" in remote
assert "Update.write(portalFileBuf_, (size_t)bytesRead)" in remote_http
assert "UploadIdleTimeoutMs = 30000U" in remote_http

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
assert "showLegacyRemoteMigration(monitor)" in controller
assert "mode: 'no-cors'" in controller
assert "body: new Blob([bytes])" in controller
assert "confirmLegacyRemoteMigration(monitor)" in controller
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

print("PASS: no release-server changes, 0.7.2 migration and 0.7.3 direct pull")
print("PASS: trust boundary, manifest hash verification, streaming OTA and reboot")
