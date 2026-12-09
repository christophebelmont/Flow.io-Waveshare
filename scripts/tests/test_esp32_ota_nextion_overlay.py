#!/usr/bin/env python3
"""ESP32 OTA status on either local Nextion, without modifying TFT firmware."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


class NextionEsp32OtaOverlayContract(unittest.TestCase):
    def test_one_shared_allocation_free_renderer_for_all_nextion_models(self):
        shared = source("shared/hmi/NextionFirmwareUpdateOverlay.h")
        self.assertIn('if (!send("page 0"))', shared)
        self.assertIn('if (!send("cls 0"))', shared)
        self.assertLess(shared.index('if (!send("page 0"))'), shared.index('if (!send("cls 0"))'))
        self.assertIn('"MISE A JOUR"', shared)
        self.assertIn('"EN COURS"', shared)
        self.assertIn('"NE PAS ETEINDRE"', shared)
        self.assertIn('remoteDisplay ? "REMOTE DISPLAY" : "FLOW.IO"', shared)
        self.assertIn('return {800U, 480U}', shared)
        self.assertIn('return {480U, 320U}', shared)
        self.assertIn('xstr 0,%u,%u,%u,1,65535,0,1,1,1,', shared)
        self.assertNotIn('new (', shared)
        self.assertNotIn('malloc', shared)
        self.assertNotIn('std::vector', shared)

    def test_both_drivers_reuse_shared_renderer_and_restore_original_hmi_page(self):
        for prefix in ("src", "NextionRemoteDisplay/src"):
            driver = source(prefix + "/Modules/HMIModule/Drivers/NextionDriver.cpp") + "\n" + source("shared/hmi/NextionDriverUart.inc")
            header = source("shared/hmi/NextionDriver.h")
            self.assertIn('shared/hmi/NextionFirmwareUpdateOverlay.h', driver)
            self.assertIn('NextionFirmwareUpdateOverlay::draw(', driver)
            self.assertIn('bool NextionDriver::showFirmwareUpdateScreen(bool remoteDisplay)', driver)
            self.assertIn('bool NextionDriver::restoreFirmwareUpdateScreen()', driver)
            self.assertIn('const uint8_t previousPage = currentPageKnown_', driver)
            self.assertIn('restoreSavedPage_(firmwareUpdateRestorePage_)', driver)
            self.assertIn('restoreSavedPage_(previousPage)', driver)
            self.assertIn('isHomePageId_(logicalPageId)', driver)
            self.assertIn('isConfigPageId_(logicalPageId)', driver)
            self.assertIn('isAlarmPageId_(logicalPageId)', driver)
            self.assertIn('homeNavigation_.homeCommand()', driver)
            self.assertIn('sendCmd_("page pageCfgMenu")', driver)
            self.assertIn('sendCmd_("page pageAlarms")', driver)
            self.assertNotIn('sendCmdFmt_("page %u", (unsigned)firmwareUpdateRestorePage_)', driver)
            self.assertNotIn('sendCmdFmt_("page %u", (unsigned)cfg_.homePageId)', driver)
            # OTA overlay deliberately selects globals (page 0), while every
            # boot and Home restoration must select the real visible page.
            start = driver[driver.index('bool NextionDriver::begin()'):
                           driver.index('\n}', driver.index('bool NextionDriver::begin()'))]
            self.assertIn('(void)requestHomePage();', start)
            self.assertIn('bool NextionDriver::requestHomePage()', driver)
            self.assertIn('homeNavigation_.requestHome(', driver)
            self.assertIn('currentPageKnown_ = false;', driver)
            self.assertIn('bool requestHomePage();', header)
            self.assertIn('firmwareUpdateScreenActive_ = false;', driver)
            self.assertIn('bool showFirmwareUpdateScreen(bool remoteDisplay);', header)
            self.assertIn('bool restoreFirmwareUpdateScreen();', header)

    def test_flowio_local_ota_screen_on_hmi_task_only_not_during_tft_upload(self):
        hmi = source("src/Modules/HMIModule/HMIModule.cpp")
        firmware = source("src/Modules/Network/FirmwareUpdateModule/FirmwareUpdateModule.cpp")
        self.assertIn('hmiSvc_.setFirmwareUpdateScreen =', hmi)
        self.assertIn('bool HMIModule::setFirmwareUpdateScreen_(bool active)', hmi)
        self.assertIn('firmwareUpdateScreenRequested_ = active;', hmi)
        self.assertIn('firmwareScreenRequested = firmwareUpdateScreenRequested_', hmi)
        self.assertIn('nextion_.showFirmwareUpdateScreen(false)', hmi)
        self.assertIn('nextion_.restoreFirmwareUpdateScreen()', hmi)
        self.assertIn('driver_ == static_cast<IHmiDriver*>(&nextion_)', hmi)
        self.assertIn('delayNextCycle(pdMS_TO_TICKS(40));', hmi)
        self.assertIn('target != FirmwareUpdateTarget::Nextion', firmware)
        self.assertIn('setEsp32FirmwareScreen_(false);', firmware)
        self.assertIn('setHmiOtaCondition_(otaActive);', firmware)
        status = firmware[firmware.index('void FirmwareUpdateModule::setStatus_('):
                          firmware.index('void FirmwareUpdateModule::setOtaStage_(')]
        self.assertIn('const bool screenActive = state == UpdateState::Queued ||', status)
        self.assertIn('state == UpdateState::Downloading ||', status)
        self.assertIn('state == UpdateState::Flashing;', status)
        self.assertIn('setEsp32FirmwareScreen_(screenActive && target != FirmwareUpdateTarget::Nextion);', status)
        self.assertNotIn('setEsp32FirmwareScreen_(otaActive &&', status)
        # Rebooting keeps the general OTA status, but MUST release the
        # independent display before the ESP32 reset, including ZIP releases.
        self.assertIn('setHmiOtaCondition_(otaActive);', status)
        self.assertIn('setStatus_(UpdateState::Rebooting,', firmware)
        self.assertIn('localRelease_.rebootPending = true;', firmware)
        self.assertIn('if (localReleaseRebootDue) {', firmware)
        self.assertIn('ESP.restart();', firmware)
        self.assertIn('nextionHomeRecovery_.pending()', hmi)
        self.assertIn('nextion_.requestHomePage()', hmi)
        self.assertIn('HmiCommandId::HomeSyncRequest', hmi)
        self.assertIn('HMI Nextion %s Home confirmed', hmi)
        self.assertIn('HMI Nextion %s Home unconfirmed after %u retries', hmi)
        motion = hmi.split('void HMIModule::updateNextionMotionWake_', 1)[1].split('bool HMIModule::render_', 1)[0]
        self.assertIn('NextionHomeRecovery::Reason::Motion', motion)
        self.assertIn('hasNativeWakePagePolicy(', motion)
        self.assertIn('if (reload && nextionHomeRecovery_.motion()) return;', motion)
        self.assertIn('nextion_.requestMotionWake()', motion)
        self.assertLess(motion.index('MotionWakeResult::AlreadyAwake'),
                        motion.index('nextionHomeRecovery_.start('))
        loop = hmi.split('void HMIModule::loop()', 1)[1]
        self.assertIn('!nextionHomeRecovery_.motion() &&\n        (nextionSleepPending_ || remoteNextion)', loop)
        self.assertIn('!nextionHomeRecovery_.motion() &&\n        !configMenuActive_', loop)
        self.assertIn('if (!nextionHomeRecovery_.motion()) serviceRtcBridge_(now);', loop)
        self.assertIn('if (!nextionHomeRecovery_.motion()) {\n        if (nextionSkinPending_', loop)

    def test_remote_display_ota_pull_and_upload_screen_restored_on_failures(self):
        portal = source("NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp")
        udp = source("NextionRemoteDisplay/src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp")
        self.assertIn('hmiService_.setFirmwareUpdateScreen =', udp)
        self.assertIn('nextion_.showFirmwareUpdateScreen(true)', udp)
        self.assertIn('nextion_.restoreFirmwareUpdateScreen()', udp)
        self.assertIn('if (firmwareUpdateScreenActive_) {', udp)
        self.assertIn('sendPing_(nowMs);', udp)
        self.assertIn('requestFullRefresh_("esp32-ota-aborted", true)', udp)
        pull = portal.split('void WifiProvisioningModule::handleFirmwarePull_', 1)[1]
        pull, direct = pull.split('void WifiProvisioningModule::handleFirmwareUpload_', 1)
        direct = direct.split('// Flow.io remote-display Nextion OTA', 1)[0]
        self.assertIn('setEsp32OtaScreen_(true);', pull)
        self.assertIn('setEsp32OtaScreen_(false);', pull)
        self.assertIn('schedulePortalReboot_(1500U)', pull)
        self.assertGreaterEqual(pull.count('setEsp32OtaScreen_(false);'), 2)
        self.assertLess(pull.rfind('setEsp32OtaScreen_(false);'),
                        pull.rfind('schedulePortalReboot_(1500U)'))
        self.assertIn('setEsp32OtaScreen_(true);', direct)
        self.assertEqual(direct.count('setEsp32OtaScreen_(false);'), 4)
        self.assertLess(direct.rfind('setEsp32OtaScreen_(false);'),
                        direct.rfind('schedulePortalReboot_(1500U)'))
        self.assertIn('schedulePortalReboot_(1500U)', direct)

    def test_hmi7_home_script_acknowledges_post_ota_restoration(self):
        for model in ("NX4832K035_011", "NX8048P050_011"):
            page = source(f"nextion/releases/7.0.0/FlowIO_Nextion_{model}-7.0.0/source/pages/pageHome.nx")
            self.assertIn("on pageHome.load:", page)
            self.assertIn("printh 23 02 50 00", page)
            self.assertIn("printh 23 03 60 03 00", page)
        # globals is not the visible Home page, despite legacy state code 0.
        for model in ("NX4832K035_011", "NX8048P050_011"):
            self.assertIn('name = "globals"',
                          source(f"nextion/releases/7.0.0/FlowIO_Nextion_{model}-7.0.0/source/pages/globals.page.toml"))
            self.assertIn('name = "pageHome"',
                          source(f"nextion/releases/7.0.0/FlowIO_Nextion_{model}-7.0.0/source/pages/pageHome.page.toml"))

    def test_only_esp32_ota_alters_display_and_firmware_path_stays_intact(self):
        portal = source("NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp")
        assert 'handleNextionFirmwarePull_' in portal
        nextion_ota = portal.split('void WifiProvisioningModule::handleNextionFirmwarePull_', 1)[1]
        self.assertNotIn('setEsp32OtaScreen_(', nextion_ota)
        self.assertIn('verify.update(portalFileBuf_', nextion_ota)
        self.assertLess(nextion_ota.index('OtaSha256::matches(digest, expectedDigest)'), nextion_ota.index('hmiSvc_->uploadNextionFirmware('))
        self.assertIn('mbedtls_sha256_update(&ctx_', source('shared/core/OtaSha256Context.h'))
        self.assertIn('hmiSvc_->uploadNextionFirmware(', nextion_ota)
        for prefix in ("src", "NextionRemoteDisplay/src"):
            hmi = source(prefix + "/Core/Services/IHmi.h")
            self.assertIn('bool (*setFirmwareUpdateScreen)(void* ctx, bool active)', hmi)


if __name__ == "__main__":
    unittest.main(verbosity=2)

