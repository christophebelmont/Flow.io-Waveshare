#!/usr/bin/env python3
"""Regression contracts: cached Nextion metadata is never OTA authorization.

These checks are runnable on a host without hardware. Physical UART/OTA tests
still have to be performed on the ESP32 and its attached Nextion.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
CLIENT = ROOT / "NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule"
PORTAL = ROOT / "NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp"


class IdentityCacheContract(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.client = (CLIENT / "FlowConnectDisplayUdpClientModule.cpp").read_text(encoding="utf-8")
        cls.header = (CLIENT / "FlowConnectDisplayUdpClientModule.h").read_text(encoding="utf-8")
        cls.portal = PORTAL.read_text(encoding="utf-8")
        cls.server = (ROOT / "src/Modules/Network/HmiUdpServerModule/"
                      "HmiUdpServerModule.cpp").read_text(encoding="utf-8")

    def test_sleep_timeout_configuration_is_independent_of_home_and_acknowledged_after_uart(self):
        wire = (ROOT / "shared/hmi/HmiWireTypes.h").read_text(encoding="utf-8")
        self.assertIn("SleepTimeout = 16", wire)
        self.assertIn("uint16_t seconds;", wire)
        handler = self.client.split("case HmiUdpMsgType::SleepTimeout: {", 1)[1].split(
            "case HmiUdpMsgType::HomeStateBits:", 1)[0]
        self.assertIn("!linked_", handler)
        self.assertIn("!sleepTimeoutApplied_ || appliedSleepTimeout_ != p->seconds", handler)
        self.assertLess(handler.index("nextion_.configureSleep"), handler.index("sendAck_"))
        self.assertIn("if (!sleepTimeoutApplied_) break;", handler)
        self.assertIn("msgType != HmiUdpMsgType::SleepTimeout", self.client)
        server = self.server.split("bool HmiUdpServerModule::sendSleepTimeout", 1)[1].split(
            "bool HmiUdpServerModule::sendHomeAlarmBits", 1)[0]
        self.assertNotIn("shouldSuppressUiTx_", server)
        self.assertIn("HMI_UDP_FLAG_ACK_REQUIRED", server)
        for path in ("src/Modules/HMIModule/Drivers/NextionDriver.cpp",
                     "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp"):
            driver = (ROOT / path).read_text(encoding="utf-8") + "\n" + (ROOT / "shared/hmi/NextionDriverUart.inc").read_text(encoding="utf-8")
            config = driver.split("bool NextionDriver::configureSleep", 1)[1].split(
                "bool NextionDriver::refreshSleepState", 1)[0]
            self.assertLess(config.index("wakeFromSleep"), config.index("thsp=%u"))
            self.assertIn('readNumber_("thsp", applied, 140U)', config)
            self.assertIn("applied == noTouchSeconds", config)

    def test_remote_nextion_uses_remote_wifi_rssi_without_changing_other_state(self):
        hmi = (ROOT / "src/Modules/HMIModule/HMIModule.cpp").read_text(
            encoding="utf-8")
        shared = (ROOT / "shared/hmi/HmiWifiRssi.h").read_text(encoding="utf-8")
        self.assertIn('#include "Core/Hmi/HmiWifiRssi.h"', hmi)
        self.assertIn('HmiWifiRssi::levelFromRssi(wifiSvc_->getRssi(wifiSvc_->ctx))', hmi)
        self.assertIn('HmiWifiRssi::withLevel(bits, level)', hmi)
        self.assertIn('#include "Core/Hmi/HmiWifiRssi.h"', self.client)
        bits_handler = self.client[self.client.index('case HmiUdpMsgType::HomeStateBits:'):
                                   self.client.index('case HmiUdpMsgType::HomeAlarmBits:')]
        self.assertIn('const bool localWifiConnected = wifiConnected_();', bits_handler)
        self.assertIn('HmiWifiRssi::withRssi(', bits_handler)
        self.assertIn('localWifiConnected ? (int32_t)WiFi.RSSI() : -127', bits_handler)
        self.assertIn('nextion_.publishHomeStateBits(displayBits)', bits_handler)
        self.assertNotIn('nextion_.publishHomeStateBits(p->stateBits)', bits_handler)
        self.assertIn('if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U)', bits_handler)
        self.assertIn('(void)sendAck_(header.seq)', bits_handler)
        self.assertIn('LevelShift = 16U', shared)
        self.assertIn('stateBits & ~LevelMask', shared)

    def test_wifi_rssi_levels_and_state_preservation_native(self):
        compiler = shutil.which("g++") or shutil.which("clang++")
        if compiler is None:
            self.skipTest("C++ compiler unavailable")
        code = r"""
#include <cassert>
#include <cstdint>
#include "shared/hmi/HmiWifiRssi.h"
int main() {
    using namespace HmiWifiRssi;
    assert(levelFromRssi(-127) == 0);
    assert(levelFromRssi(-90) == 1);
    assert(levelFromRssi(-85) == 1);
    assert(levelFromRssi(-84) == 2);
    assert(levelFromRssi(-82) == 2);
    assert(levelFromRssi(-76) == 2);
    assert(levelFromRssi(-75) == 3);
    assert(levelFromRssi(-68) == 3);
    assert(levelFromRssi(-67) == 4);
    assert(levelFromRssi(-30) == 4);
    const uint32_t sourceBits = 0xD5A5FF5AU;
    for (int32_t rssi = -100; rssi <= -30; rssi++) {
        const uint32_t out = withRssi(sourceBits, true, rssi);
        assert((out & ~LevelMask) == (sourceBits & ~LevelMask));
        assert(((out & LevelMask) >> LevelShift) == levelFromRssi(rssi));
    }
    const uint32_t offline = withRssi(sourceBits, false, -30);
    assert((offline & LevelMask) == 0U);
    assert((offline & ~LevelMask) == (sourceBits & ~LevelMask));
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as path:
            src = Path(path) / "wifi_rssi_test.cpp"
            output = Path(path) / "wifi_rssi_test"
            src.write_text(code, encoding="utf-8")
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT), str(src), "-o", str(output)],
                           check=True, capture_output=True, text=True)
            subprocess.run([str(output)], check=True, capture_output=True, text=True)

    def test_initial_cache_only_from_real_uart_identity(self):
        self.assertIn('if (nextion_.hasDisplayIdentity()) rememberDetectedDisplayIdentity_();', self.client)
        self.assertIn('store.putString("model", physical.model)', self.client)
        self.assertIn('const HmiDisplayIdentity& physical = nextion_.displayIdentity();', self.client)
        self.assertIn('parseNextionDisplayModel(model, parsed)', self.client)
        for model in ("NX4832K035_011", "NX8048P050_011", "NX8048P070_011"):
            self.assertIn(model, self.client)
        self.assertIn('strcmp(cachedDisplayIdentity_.model, physical.model) != 0', self.client)

    def test_sleep_or_reconnection_only_reports_model_verified_this_boot(self):
        publish = self.client[self.client.index('bool FlowConnectDisplayUdpClientModule::sendDisplayIdentity_()'):
                              self.client.index('void FlowConnectDisplayUdpClientModule::serviceIdentityReport_')]
        self.assertIn('const bool verified = verifiedIdentity_.read(physical);', publish)
        self.assertIn('if (!verified) return false;', publish)
        self.assertIn('portENTER_CRITICAL(&verifiedIdentityMux_);', publish)
        self.assertIn('portEXIT_CRITICAL(&verifiedIdentityMux_);', publish)
        self.assertIn('strncpy(payload.model, physical.model', publish)
        self.assertNotIn('cachedDisplayIdentityKnown_', publish)
        self.assertNotIn('cachedDisplayIdentity_', publish)
        self.assertIn('if (linked_ && force) (void)sendDisplayIdentity_();', self.client)
        self.assertIn('HMI_UDP_FLAG_ACK_REQUIRED', publish)
        self.assertIn('header.ack == identityPendingSeq_', self.client)
        self.assertIn('identityReportPending_ = false;', self.client)
        self.assertIn('IdentityAckRetryMs = 2500U', self.header)
        self.assertIn('serviceIdentityReport_(nowMs);', self.client)
        self.assertIn('sendHello_(nowMs, true);', self.client)

    def test_repeated_hello_while_asleep_and_no_uart_queries(self):
        sleeping = self.client[self.client.index('if (nextionSleeping) {'):
                               self.client.index('const bool versionProbeSafe =')]
        self.assertIn('serviceIdentityReport_(nowMs);', sleeping)
        self.assertIn('sendHello_(nowMs, true);', sleeping)
        self.assertIn('sendPing_(nowMs, SleepPingPeriodMs);', sleeping)
        self.assertNotIn('detectDisplayIdentity(', sleeping)
        retry = self.client[self.client.index('void FlowConnectDisplayUdpClientModule::serviceIdentityReport_'):
                            self.client.index('// NVS holds a *hint*')]
        self.assertIn('identityPendingSeq_ != 0U', retry)
        self.assertIn('IdentityAckRetryMs', retry)

    def test_flowio_only_acks_validated_physical_identity(self):
        switch = self.server[self.server.index('case HmiUdpMsgType::DisplayIdentity:'):
                             self.server.index('case HmiUdpMsgType::Hello:')]
        self.assertIn('if (!parseNextionDisplayModel(report->model, identity)', switch)
        self.assertIn('if (!supported) return;', switch)
        self.assertIn('remoteDisplayIdentityDetected_ = true;', switch)
        self.assertIn('(void)sendAck_(header.seq);', switch)
        self.assertGreater(switch.index('(void)sendAck_(header.seq);'),
                           switch.index('remoteDisplayIdentityDetected_ = true;'))
        self.assertIn('type != HmiUdpMsgType::DisplayIdentity', self.server)
        # New authenticated ESP32 boot must invalidate its old model at Flow.io
        # even when DHCP assigned the exact same IP address.
        hello = self.server[self.server.index('case HmiUdpMsgType::Hello:'):
                            self.server.index('case HmiUdpMsgType::Ping:')]
        # A first Hello with ack=0 must also clear the old identity when the
        # heuristic misses an extremely fast same-IP reboot (seq repeats).
        self.assertIn('if (header.ack == 0U && remoteDisplayIdentityDetected_)', hello)
        self.assertIn('fresh Hello without ACK', hello)
        self.assertLess(hello.index('if (header.ack == 0U && remoteDisplayIdentityDetected_)'),
                        hello.index('const bool newDisplayProcess'))
        new_process = hello[hello.index('if (newDisplayProcess) {'):]
        self.assertIn('remoteDisplayIdentity_ = HmiDisplayIdentity{};', new_process)
        self.assertIn('remoteDisplayIdentityDetected_ = false;', new_process)
        self.assertLess(new_process.index('remoteDisplayIdentityDetected_ = false;'),
                        new_process.index('++remoteBootGeneration_'))

    def test_wake_forces_fresh_uart_identity_when_idle(self):
        self.assertIn('if (event.type == HmiEventType::DisplayWake)', self.client)
        self.assertIn('identityRefreshPending_ = true;', self.client)
        self.assertIn('nextion_.detectDisplayIdentity(0U, forceIdentityCheck)', self.client)
        self.assertIn('IdentityRecheckPeriodMs = 300000U', self.header)
        self.assertIn('identityReportPending_ = true;', self.client)

    def test_tft_recovery_retries_initial_handshake_at_factory_baud(self):
        driver = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text(
            encoding="utf-8") + "\n" + (ROOT / "shared/hmi/NextionDriverUart.inc").read_text(encoding="utf-8")
        header = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.h").read_text(
            encoding="utf-8") + (ROOT / "shared/hmi/NextionDriver.h").read_text(encoding="utf-8")
        start = driver.index("bool NextionDriver::uploadFirmware(")
        end = driver.index("\n}", driver.index("bool NextionDriver::uploadFirmware("))
        upload = driver[start:end]
        engine = (ROOT / "shared/hmi/NextionTftUpload.h").read_text(encoding="utf-8")
        self.assertIn("UploadBaud = 460800U", engine)
        self.assertIn("PacketSize = 4096U", engine)
        self.assertIn("RecoveryBaud = 9600U", engine)
        self.assertIn("DRAKJHSUYDGBNCJHGJKSHBDN", engine)
        self.assertIn('send("")', engine)
        self.assertIn("waitByte(serial, 0x05, InitialAckTimeoutMs)", engine)
        self.assertLess(upload.index("session.begin("), upload.index("session.write("))
        self.assertLess(upload.index("if (!session.begin("), upload.index("session.write("))
        self.assertIn("session.complete(", upload)
        self.assertIn("session.acknowledgeIntermediate(", upload)
        self.assertIn("const auto result = start(", engine)
        self.assertIn("const auto result = transfer(", engine)
        self.assertIn("const auto result = finish(", engine)
        self.assertIn("lastUploadCommandBaud_", upload)
        self.assertIn("uint32_t lastUploadCommandBaud() const", header)
        finish = engine.split("FinishResult finish(", 1)[1]
        self.assertLess(finish.index("acknowledgePacket(serial)"), finish.index("waitReady(serial)"))
        self.assertNotIn("send(", finish)

    def test_tft_preflight_reuses_this_boot_uart_identity(self):
        start = self.client.index("bool FlowConnectDisplayUdpClientModule::getNextionDisplayIdentity_")
        end = self.client.index("bool FlowConnectDisplayUdpClientModule::uploadNextionFirmware_", start)
        preflight = self.client[start:end]
        header = (ROOT / "shared/hmi/NextionVerifiedIdentitySession.h").read_text(
            encoding="utf-8")
        driver = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text(
            encoding="utf-8") + "\n" + (ROOT / "shared/hmi/NextionDriverUart.inc").read_text(encoding="utf-8")
        # A fresh UART observation is recorded in this-boot RAM, NOT NVS.
        capture = self.client[self.client.index('void FlowConnectDisplayUdpClientModule::rememberDetectedDisplayIdentity_'):
                              self.client.index('void FlowConnectDisplayUdpClientModule::probeNextionVersion_')]
        self.assertIn('verifiedIdentity_.rememberPhysical(physical)', capture)
        self.assertIn('portENTER_CRITICAL(&verifiedIdentityMux_);', capture)
        self.assertIn('portEXIT_CRITICAL(&verifiedIdentityMux_);', capture)
        self.assertIn('NextionVerifiedIdentitySession verifiedIdentity_{};', self.header)
        self.assertIn('portMUX_TYPE verifiedIdentityMux_ = portMUX_INITIALIZER_UNLOCKED;', self.header)
        self.assertIn('HmiDisplayIdentity identity_{};', header)
        self.assertIn('bool known_ = false;', header)
        self.assertIn('bool read(HmiDisplayIdentity& out) const', header)
        self.assertIn('bool rememberPhysical(const HmiDisplayIdentity& observed)', header)
        # Repeated TFT flash after UART verification succeeds without
        # fresh probes, even if the driver resets its transient identity.
        self.assertIn('const bool previouslyVerified = verifiedIdentity_.read(*out);', preflight)
        self.assertIn('if (previouslyVerified) {', preflight)
        self.assertLess(preflight.index('if (previouslyVerified) {'),
                        preflight.index('xSemaphoreTake(nextionMutex_'))
        self.assertIn('source=this_boot_uart_session', preflight)
        self.assertIn('bool verified = nextion_.hasDisplayIdentity();', preflight)
        self.assertIn('nextion_.detectDisplayIdentity(1200U, true)', preflight)
        self.assertIn('for (uint8_t attempt = 0U; attempt < 3U && !verified; ++attempt)', preflight)
        self.assertIn('const bool accepted = verifiedIdentity_.read(*out);', preflight)
        self.assertIn('return accepted;', preflight)
        self.assertNotIn('cachedDisplayIdentityKnown_', preflight)
        self.assertNotIn('cachedDisplayIdentity_', preflight)
        self.assertIn('no physical UART identity detected this boot', preflight)
        self.assertIn('invalidateDisplayIdentity_();', driver[driver.index('bool NextionDriver::uploadFirmware('):
                                                    driver.index("\n}", driver.index("bool NextionDriver::uploadFirmware("))])
        self.assertIn('getLocalDisplayIdentity(hmiSvc_->ctx, &physical)', self.portal)
        self.assertIn('NextionTftRecovery::allowed(physicalKnown ? &physical : nullptr,', self.portal)
        self.assertIn('tft_recovery_model_mismatch', self.portal)
        self.assertIn('nextion_model_not_detected', self.portal)
        self.assertIn('getLocalDisplayIdentity(hmiSvc_->ctx, &connectedDisplay)', self.portal)
        self.assertIn('isNextionDisplayCompatible(connectedDisplay, targetModel)', self.portal)

    def test_verified_identity_session_native(self):
        compiler = shutil.which("g++") or shutil.which("clang++")
        if compiler is None:
            self.skipTest("C++ compiler unavailable")
        code = r"""
#include <cassert>
#include <cstring>
#include "shared/hmi/NextionVerifiedIdentitySession.h"
#include "shared/hmi/NextionDisplayIdentity.h"
int main() {
    NextionVerifiedIdentitySession thisBoot;
    HmiDisplayIdentity received{};
    // NVS may have a last-known 7-inch model, but a new ESP32 boot must
    // NOT accept it without a physical UART connect in this same boot.
    HmiDisplayIdentity nvsHint{};
    assert(parseNextionDisplayModel("NX8048P070_011", nvsHint));
    assert(!thisBoot.read(received));
    HmiDisplayIdentity incomplete{};
    assert(!thisBoot.rememberPhysical(incomplete));
    assert(!thisBoot.read(received));
    // The real 7-inch screen answered UART connect during this boot.
    HmiDisplayIdentity physical{};
    assert(parseNextionDisplayModel("NX8048P070_011", physical));
    assert(thisBoot.rememberPhysical(physical));
    assert(thisBoot.read(received));
    assert(isNextionDisplayCompatible(received, "NX8048P070_011"));
    assert(!isNextionDisplayCompatible(received, "NX8048P050_011"));
    // A .tft reflash clears the driver's volatile parser, but NOT the
    // physically verified identity of the attached panel during this boot.
    physical = HmiDisplayIdentity{};
    assert(thisBoot.read(received));
    assert(std::strcmp(received.model, "NX8048P070_011") == 0);
    // A real newly confirmed identity (unusual during one boot) supersedes
    // the old one; an NVS hint never does.
    HmiDisplayIdentity newPhysical{};
    assert(parseNextionDisplayModel("NX4832K035_011", newPhysical));
    assert(thisBoot.rememberPhysical(newPhysical));
    assert(thisBoot.read(received));
    assert(isNextionDisplayCompatible(received, "NX4832K035_011"));
    assert(!isNextionDisplayCompatible(received, "NX8048P070_011"));
    // A fresh object simulates a RemoteDisplay ESP32 reboot.
    NextionVerifiedIdentitySession anotherBoot;
    assert(!anotherBoot.read(received));
}
"""
        with tempfile.TemporaryDirectory() as path:
            src = Path(path) / "nextion_identity_session.cpp"
            output = Path(path) / "nextion_identity_session"
            src.write_text(code, encoding="utf-8")
            subprocess.run([compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT), str(src),
                            str(ROOT / "shared/hmi/NextionDisplayIdentity.cpp"),
                            "-o", str(output)],
                           check=True, capture_output=True, text=True)
            subprocess.run([str(output)], check=True, capture_output=True, text=True)

    def test_manual_nextion_restart_is_uart_only_and_ota_safe(self):
        html = (ROOT / "NextionRemoteDisplay/data/webinterface/light.html").read_text(
            encoding="utf-8")
        js = (ROOT / "NextionRemoteDisplay/data/webinterface/light.js").read_text(
            encoding="utf-8")
        service = (ROOT / "NextionRemoteDisplay/src/Core/Services/IHmi.h").read_text(
            encoding="utf-8")
        driver = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text(
            encoding="utf-8") + "\n" + (ROOT / "shared/hmi/NextionDriverUart.inc").read_text(encoding="utf-8")
        self.assertIn('id="nextionRebootBtn"', html)
        self.assertIn('id="rebootBtn"', html)
        self.assertLess(html.index('id="nextionRebootBtn"'), html.index('id="rebootBtn"'))
        self.assertIn('"/api/system/nextion/restart"', js)
        self.assertIn('"X-Flowio-Nextion-Restart": "1"', js)
        self.assertIn('nextion_restart_sent', js)
        self.assertIn('restartNextion)(void* ctx)', service)
        self.assertIn('nextionRestartHeader', self.portal)
        self.assertIn('hmiSvc_->restartNextion(hmiSvc_->ctx)', self.portal)
        restart = self.client[self.client.index('bool FlowConnectDisplayUdpClientModule::restartNextion_()'):
                              self.client.index('bool FlowConnectDisplayUdpClientModule::setFirmwareUpdateScreen_(')]
        self.assertIn('xSemaphoreTake(nextionMutex_', restart)
        self.assertIn('!firmwareUpdateScreenActive_', restart)
        self.assertIn('nextion_.restartDisplay()', restart)
        self.assertNotIn('esp_restart()', restart)
        command = driver[driver.index('bool NextionDriver::restartDisplay()'):
                         driver.index('\n}', driver.index('bool NextionDriver::restartDisplay()'))]
        self.assertIn('sendCmd_("rest")', command)
        self.assertIn('cfg_.serial->flush()', command)
        self.assertNotIn('esp_restart()', command)
        self.assertIn('nextionRestartQuietUntilMs_', self.client)
        self.assertIn('requestFullRefresh_("nextion-web-restart", true);', self.client)

    def test_explicit_tft_upload_wakes_even_if_sleep_flag_is_stale(self):
        start = self.client.index("bool FlowConnectDisplayUdpClientModule::uploadNextionFirmware_")
        end = self.client.index("void FlowConnectDisplayUdpClientModule::probeNextionPresence_", start)
        uploader = self.client[start:end]
        self.assertIn('const bool awake = nextion_.wakeFromSleep();', uploader)
        self.assertIn('const bool ok = awake && nextion_.uploadFirmware(', uploader)
        self.assertNotIn('if (nextion_.isSleeping())', uploader)

    def test_fresh_identity_state_is_reset_on_boot_and_after_uart_upload(self):
        driver = (ROOT / "NextionRemoteDisplay/src/Modules/HMIModule/Drivers/NextionDriver.cpp").read_text(
            encoding="utf-8") + "\n" + (ROOT / "shared/hmi/NextionDriverUart.inc").read_text(encoding="utf-8")
        begin = driver[driver.index('bool NextionDriver::begin()'):
                       driver.index("\n}", driver.index('bool NextionDriver::begin()'))]
        self.assertIn('invalidateDisplayIdentity_();', begin)
        reset = driver.split('void NextionDriver::invalidateDisplayIdentity_()', 1)[1].split('\n}', 1)[0]
        self.assertIn('identityDetected_ = false;', reset)
        self.assertIn('versionDetected_ = false;', reset)
        self.assertIn('(void)detectDisplayIdentity();', begin)
        upload = driver[driver.index('bool NextionDriver::uploadFirmware('):
                        driver.index("\n}", driver.index("bool NextionDriver::uploadFirmware("))]
        self.assertIn('invalidateDisplayIdentity_();', upload)
        detect = driver[driver.index('bool NextionDriver::detectDisplayIdentity('):
                        driver.index('bool NextionDriver::detectDisplayVersion(')]
        self.assertIn('identityDetected_ = true;', detect)


if __name__ == "__main__":
    unittest.main(verbosity=2)

