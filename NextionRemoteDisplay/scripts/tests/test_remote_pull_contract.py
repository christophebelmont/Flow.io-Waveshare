#!/usr/bin/env python3
"""Contract tests for the browser/RemoteDisplay bounded HTTP pull OTA.

These are host-side guards/simulations, not a substitute for ESP32 compilation
or a physical OTA/reboot test.
"""
from pathlib import Path
import hashlib
import subprocess
import tempfile
import shutil
import unittest

ROOT = Path(__file__).resolve().parents[3]
REMOTE = ROOT / "NextionRemoteDisplay"


class RemotePullContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cpp = (REMOTE / "src/Modules/Network/WifiProvisioningModule/"
                   "WifiProvisioningModule.cpp").read_text(encoding="utf-8")
        cls.header = (REMOTE / "src/Modules/Network/WifiProvisioningModule/"
                      "WifiProvisioningModule.h").read_text(encoding="utf-8")
        cls.frame = (REMOTE / "data/webinterface/light.js").read_text(encoding="utf-8")
        cls.flow = (ROOT / "data/webinterface/app.js").read_text(encoding="utf-8")

    def test_configurable_artifact_paths(self):
        compiler = shutil.which("c++") or shutil.which("g++")
        if not compiler:
            self.skipTest("host C++ compiler unavailable")
        flow_cpp = (ROOT / "src/Modules/Network/WebInterfaceModule/"
                    "RemoteNextionOta.cpp").read_text(encoding="utf-8")
        self.assertIn("new URL(release.artifact.path, upgradeManifestState.manifestUrl).pathname", self.flow)
        self.assertIn("validOtaArtifactPath(uri, name)", self.cpp)
        self.assertIn("validOtaArtifactPath(path, filename)", self.cpp)
        self.assertIn("validOtaArtifactPath(slash, filename)", flow_cpp)
        for source in (self.cpp, flow_cpp):
            start = source.index("static bool validOtaArtifactPath(")
            end = source.index("\n}", start) + 2
            helper = source[start:end]
            program = '#include <cstring>\n#include <cassert>\n' + helper + r'''
int main() {
    const char* names[] = {"FlowIO_RemoteDisplay_ESP32-2026.12.1.bin",
                           "FlowIO_Nextion_NX8048P050_011-7.0.0.tft"};
    const char* dirs[] = {"/", "/binary/", "/firmwares/", "/flowio/dev/", "/flowio/stable/"};
    for (auto name : names) {
        for (auto dir : dirs) {
            char path[256];
            std::strcpy(path, dir);
            std::strcat(path, name);
            assert(validOtaArtifactPath(path, name));
        }
        const char* bad[] = {"/../", "/./", "//", "/a//", "/a%2f/", "/a?b/", "/a\\\\b/"};
        for (auto dir : bad) {
            char path[256];
            std::strcpy(path, dir);
            std::strcat(path, name);
            assert(!validOtaArtifactPath(path, name));
        }
        assert(!validOtaArtifactPath("/binary/wrong.bin", name));
    }
}
'''
            with tempfile.TemporaryDirectory() as tmp:
                cpp = Path(tmp) / "paths.cpp"
                exe = Path(tmp) / "paths"
                cpp.write_text(program, encoding="utf-8")
                subprocess.run([compiler, "-std=c++11", str(cpp), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)

    def test_configurable_server_and_browser_paths(self):
        server = (ROOT / "src/Modules/Network/WebInterfaceModule/"
                  "WebInterfaceServer.cpp").read_text(encoding="utf-8")
        self.assertNotIn('path != "/binary"', server)
        self.assertNotIn('cfg["update_path"] | "/binary"', server)
        self.assertEqual(server.count('!cfg["update_path"].is<const char*>()'), 2)
        self.assertEqual(server.count('String path = String(cfg["update_path"].as<const char*>());'), 2)
        self.assertEqual(server.count('!privateLan || !portValid || !pathValid'), 2)
        self.assertEqual(server.count('host + (path == "/" ? String("") : path) + "/" + filename'), 2)
        self.assertNotIn('source.pathname !== "/binary/"', self.frame)
        self.assertEqual(self.frame.count('!validManifestArtifactPath(source.pathname, data.filename)'), 2)
        node = shutil.which("node")
        if not node:
            self.skipTest("Node.js unavailable")
        start = self.frame.index("function validManifestArtifactPath(")
        end = self.frame.index("\n}", start) + 2
        helper = self.frame[start:end]
        program = helper + r'''
const assert = require("node:assert/strict");
for (const name of ["FlowIO_RemoteDisplay_ESP32-2026.12.1.bin",
                    "FlowIO_Nextion_NX8048P050_011-7.0.0.tft"]) {
  for (const dir of ["/", "/binary/", "/firmwares/", "/flowio/dev/", "/flowio/stable/"])
    assert(validManifestArtifactPath(dir + name, name));
  for (const dir of ["/../", "/./", "//", "/a//", "/a%2f/", "/a?b/"])
    assert(!validManifestArtifactPath(dir + name, name));
  assert(!validManifestArtifactPath("/wrong.bin", name));
}
'''
        subprocess.run([node, "-e", program], check=True)

    def test_native_pull_uses_bounded_buffer_and_ota_partition(self):
        for needle in ('handleFirmwarePull_(client, contentLen)',
                       'HTTPClient http;', 'http.getStreamPtr()',
                       'Update.begin(expectedSize, U_FLASH)',
                       'source->read(portalFileBuf_, count)',
                       'if (count > sizeof(portalFileBuf_))',
                       'mbedtls_sha256_update', 'mbedtls_sha256_finish',
                       'if (!failure && !Update.end(false))',
                       'Update.abort()', '0x180000U'):
            with self.subTest(needle=needle):
                self.assertIn(needle, self.cpp)
        self.assertIn('uint8_t portalFileBuf_[256]', self.header)

    def test_hardened_transport_and_origin(self):
        for needle in ('HTTPC_DISABLE_FOLLOW_REDIRECTS',
                       'release_host_not_private_lan',
                       'invalid_pull_path', 'invalid_pull_sha256',
                       'release_size_or_http_mismatch',
                       'pull_timeout_or_browser_disconnected'):
            with self.subTest(needle=needle):
                self.assertIn(needle, self.cpp)
        self.assertIn('trustedFlowioParent()', self.frame)
        self.assertIn('data.command === "pull-url"', self.frame)
        self.assertIn("command: 'pull-url'", self.flow)
        self.assertIn('data.auto_pull_v1 === true', self.flow)
        self.assertNotIn('const response = await fetch(release.url', self.flow)

    def test_nextion_tft_direct_http_and_uart_preverification(self):
        for needle in ('handleNextionFirmwarePull_(client, contentLen)',
                       'parseNextionArtifactFilename(filename',
                       'getLocalDisplayIdentity(hmiSvc_->ctx, &physical)',
                       'NextionTftRecovery::allowed(physicalKnown ? &physical : nullptr,',
                       'tft_release_host_not_private_lan',
                       'invalid_tft_pull_path', 'HTTPC_DISABLE_FOLLOW_REDIRECTS',
                       'mbedtls_sha256_update(&verify', 'strcmp(digestText, expectedSha)',
                       'report("verified", imageSize)',
                       'hmiSvc_->uploadNextionFirmware(',
                       'mbedtls_sha256_update(transfer->sha',
                       'tft_second_pass_integrity_failed_after_uart',
                       'report("accepted", imageSize)'):
            with self.subTest(needle=needle):
                self.assertIn(needle, self.cpp)
        self.assertIn('void handleNextionFirmwarePull_', self.header)
        self.assertIn('data.command === "pull-tft"', self.frame)
        self.assertIn('/api/upgrade/remote-nextion/start', self.flow)
        self.assertIn('startRemoteNextionFirmwareTransfer(monitor)', self.flow)
        self.assertIn('auto_nextion_pull_v1: flowioOtaMode === "nextion"', self.frame)
        self.assertNotIn('fetch(release.url', self.flow)

    def test_nextion_http_preflight_keeps_model_safety_and_diagnostics(self):
        # The source peer and physical model must be checked before either
        # HTTP image download or the irreversible whmi-wri UART command.
        operation = self.cpp.split("void WifiProvisioningModule::handleNextionFirmwarePull_", 1)[1]
        preflight = operation.split("// Restrict HTTP fetches", 1)[0]
        self.assertIn("getPairedFlowioIp", preflight)
        self.assertIn("getLocalDisplayIdentity(hmiSvc_->ctx, &physical)", preflight)
        self.assertIn('nextion_model_not_detected', preflight)
        self.assertIn('NextionTftRecovery::allowed(physicalKnown ? &physical : nullptr,', preflight)
        self.assertIn('requestedModel, recoveryRequested)', preflight)
        self.assertIn('strcmp(recoveryModel, requestedModel) != 0', preflight)
        self.assertNotIn('cachedDisplayIdentity_', preflight)
        self.assertIn('HTTPClient http;', operation)

    def test_incremental_write_success_simulation(self):
        firmware = bytes((n * 41 + 13) & 255 for n in range(71113))
        digest = hashlib.sha256(firmware).hexdigest()
        for packet_size in (1, 7, 64, 256, 1500):
            sha = hashlib.sha256()
            inactive_slot = bytearray()
            max_write = 0
            for offset in range(0, len(firmware), packet_size):
                packet = firmware[offset:offset + packet_size]
                for n in range(0, len(packet), 256):
                    part = packet[n:n + 256]
                    max_write = max(max_write, len(part))
                    sha.update(part)
                    inactive_slot.extend(part)
            self.assertEqual(sha.hexdigest(), digest)
            self.assertEqual(inactive_slot, firmware)
            self.assertLessEqual(max_write, 256)

    def test_corrupted_or_truncated_image_cannot_activate(self):
        firmware = bytes(range(256)) * 300
        digest = hashlib.sha256(firmware).hexdigest()
        for payload, expected in ((firmware[:-1], len(firmware)),
                                  (firmware + b"bad", len(firmware) + 3)):
            # An OTA is never committed until received == expected AND digest matches.
            received = len(payload)
            claimed_digest = digest
            permitted = (received == expected and
                         hashlib.sha256(payload).hexdigest() == claimed_digest)
            self.assertFalse(permitted)
        corrupted = bytes([firmware[0] ^ 1]) + firmware[1:]
        self.assertNotEqual(hashlib.sha256(corrupted).hexdigest(), digest)


if __name__ == "__main__":
    unittest.main(verbosity=2)
