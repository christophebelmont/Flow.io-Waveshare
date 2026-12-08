#!/usr/bin/env python3
"""Contract and native tests for safe Nextion DATA ERROR recovery over RemoteDisplay."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


class RemoteNextionRecoveryTests(unittest.TestCase):
    def test_native_model_safety_policy(self):
        compiler = shutil.which("g++") or shutil.which("clang++")
        if not compiler:
            self.skipTest("C++17 compiler unavailable")
        code = r"""
#include <cassert>
#include <initializer_list>
#include "shared/hmi/NextionTftRecovery.h"

int main() {
    HmiDisplayIdentity seven{};
    HmiDisplayIdentity five{};
    assert(parseNextionDisplayModel("NX8048P070_011", seven));
    assert(parseNextionDisplayModel("NX8048P050_011", five));
    for (const char* model : {"NX4832K035_011", "NX8048P050_011",
                              "NX8048P070_011"}) {
        assert(NextionTftRecovery::supportedModel(model));
        assert(NextionTftRecovery::allowed(nullptr, model, true));   // DATA ERROR
        assert(!NextionTftRecovery::allowed(nullptr, model, false)); // no consent
    }
    assert(!NextionTftRecovery::supportedModel("NX8048P043_011"));
    assert(!NextionTftRecovery::allowed(nullptr, "NX8048P043_011", true));
    assert(!NextionTftRecovery::allowed(nullptr, "", true));
    assert(NextionTftRecovery::allowed(&seven, "NX8048P070_011", false));
    assert(NextionTftRecovery::allowed(&seven, "NX8048P070_011", true));
    assert(!NextionTftRecovery::allowed(&seven, "NX8048P050_011", true));
    assert(!NextionTftRecovery::allowed(&five, "NX8048P070_011", true));
    assert(!NextionTftRecovery::allowed(&seven, "NX4832K035_011", true));
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as dirname:
            path = Path(dirname)
            src = path / "test.cpp"
            exe = path / "test"
            src.write_text(code, encoding="utf-8")
            subprocess.run(
                [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT), str(src),
                 str(ROOT / "shared/hmi/NextionDisplayIdentity.cpp"),
                 "-o", str(exe)], check=True, capture_output=True, text=True)
            subprocess.run([str(exe)], check=True, capture_output=True, text=True)

    def test_recovery_requires_explicit_manifest_model_and_paired_peer(self):
        ui = source("data/webinterface/app.js")
        flow = source("src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp")
        worker = source("src/Modules/Network/WebInterfaceModule/RemoteNextionOta.cpp")
        remote = source(
            "NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/"
            "WifiProvisioningModule.cpp")
        row = ui[ui.index("    function buildUpgradeComponentRows() {"):
                 ui.index("    function appendUpgradeVersionCell(")]
        self.assertIn("!nextionIdentityKnown;", row)
        self.assertNotIn("!nextionIdentityKnown && !remoteNextion;", row)
        self.assertIn("recoveryEntries: recoveryEntries", row)
        self.assertIn("!remoteNextionPortal", row)
        self.assertIn("if (isRecovery) params.set('recovery_model', selectedModel);", ui)
        self.assertIn("nextionRecoveryEntries(upgradeManifestState.manifest", ui)
        self.assertIn("confirmUpgradeLaunch(selectedEntry)", ui)
        start = flow[flow.index('server_.on("/api/upgrade/remote-nextion/start"'):
                     flow.index('server_.on("/api/upgrade/remote-nextion/status"')]
        self.assertIn('getRemoteDisplayIp(hmiSvc_->ctx, peerIp', start)
        self.assertIn('request->hasParam("recovery_model", true)', start)
        self.assertIn('NextionTftRecovery::supportedModel(recoveryModel)', start)
        self.assertIn('tft_recovery_model_mismatch', start)
        self.assertIn('isNextionDisplayCompatible(physical, recoveryModel)', start)
        self.assertIn('recoveryRequested ? selectedModel : nullptr', start)
        self.assertIn('job.recovery', worker)
        self.assertIn('NextionTftRecovery::allowed(known ? &identity : nullptr', worker)
        self.assertIn('if (job.recovery) request["recovery_model"] = job.model;', worker)
        self.assertIn('validTftName(filename, chosenModel)', worker)
        self.assertIn('validReleaseUrl(url, filename)', worker)
        # RemoteDisplay does not trust a browser or another LAN host.
        pull = remote[remote.index('void WifiProvisioningModule::handleNextionFirmwarePull_'):
                      remote.index('void WifiProvisioningModule::handleNextionFirmwareUpload_')]
        self.assertLess(pull.index('remote_tft_http_source_not_paired'),
                        pull.index('recovery_model'))
        self.assertIn('getPairedFlowioIp', pull)
        self.assertIn('NextionTftRecovery::allowed(physicalKnown ? &physical : nullptr', pull)
        self.assertIn('tft_recovery_model_mismatch', pull)
        self.assertIn('tft_model_mismatch', pull)
        self.assertIn('nextion_model_not_detected', pull)
        self.assertIn('verify.finish(digest)', pull)
        self.assertLess(pull.index('verify.finish(digest)'),
                        pull.index('hmiSvc_->uploadNextionFirmware('))
        self.assertIn('if (!OtaSha256::matches(digest, expectedDigest))', pull)
        self.assertLess(pull.index('if (!OtaSha256::matches(digest, expectedDigest))'),
                        pull.index('hmiSvc_->uploadNextionFirmware('))
        self.assertIn('tft_second_pass_integrity_failed_after_uart', pull)

    def test_direct_legacy_upload_not_silently_bypassed(self):
        remote = source(
            "NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/"
            "WifiProvisioningModule.cpp")
        # Only the manifest-selected streaming pull route supports recovery;
        # direct raw uploads continue to require physical UART identity.
        direct = remote[remote.index('void WifiProvisioningModule::handleNextionFirmwareUpload_'):
                        remote.index('void WifiProvisioningModule::', remote.index(
                            'void WifiProvisioningModule::handleNextionFirmwareUpload_') + 6)]
        self.assertIn('nextion_model_not_detected', direct)
        self.assertIn('getLocalDisplayIdentity(hmiSvc_->ctx, &connectedDisplay)', direct)


if __name__ == "__main__":
    unittest.main(verbosity=2)
