#include "Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.h"
#include "../../../../../shared/hmi/NextionPagePolicy.h"

#include <stdio.h>
#include <string.h>

#include "Board/BoardSerialMap.h"
#include "Core/Hmi/HmiWifiRssi.h"
#include "Core/FirmwareVersion.h"

#include <WiFi.h>
#include <Preferences.h>
#include "Modules/HMIModule/Drivers/NextionDisplayIdentity.h"
#include <esp_system.h>
#include <esp_wifi.h>

#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::FlowConnectDisplayUdpClientModule)
#include "Core/ModuleLog.h"

void FlowConnectDisplayUdpClientModule::init(ConfigStore& cfgStore, ServiceRegistry& services)
{
    cfgStore_ = &cfgStore;
    cfgStore.registerVar(tokenVar_);
    wifiSvc_ = services.get<WifiService>(ServiceId::Wifi);

    NextionDriverConfig cfg{};
    cfg.serial = &Board::SerialMap::hmiSerial();
    cfg.rxPin = Board::SerialMap::hmiRxPin();
    cfg.txPin = Board::SerialMap::hmiTxPin();
    cfg.baud = Board::SerialMap::hmiBaud();
    cfg.homePageId = 1U;
    cfg.configPageId = 2U;
    cfg.alarmPageId = 3U;
    cfg.homePageAliasId = 0U;
    cfg.configPageAliasId = 10U;
    cfg.alarmPageAliasId = 11U;
    nextion_.setConfig(cfg);
    nextion_.setDebugCallback(&FlowConnectDisplayUdpClientModule::nextionDebugCallback_, this);
    nextionMutex_ = xSemaphoreCreateMutex();
    hmiService_.ctx = this;
    hmiService_.getLocalDisplayIdentity =
        ServiceBinding::bind<&FlowConnectDisplayUdpClientModule::getNextionDisplayIdentity_>;
    hmiService_.getNextionUploadFailure =
        ServiceBinding::bind<&FlowConnectDisplayUdpClientModule::getNextionUploadFailure_>;
    hmiService_.uploadNextionFirmware =
        ServiceBinding::bind<&FlowConnectDisplayUdpClientModule::uploadNextionFirmware_>;
    hmiService_.getPairedFlowioIp =
        ServiceBinding::bind<&FlowConnectDisplayUdpClientModule::getPairedFlowioIp_>;
    hmiService_.setFirmwareUpdateScreen =
        ServiceBinding::bind<&FlowConnectDisplayUdpClientModule::setFirmwareUpdateScreen_>;
    hmiService_.restartNextion =
        ServiceBinding::bind<&FlowConnectDisplayUdpClientModule::restartNextion_>;
    if (!nextionMutex_ || !services.add(ServiceId::Hmi, &hmiService_)) {
        LOGE("FCD Nextion update service initialization failed");
    }
}

void FlowConnectDisplayUdpClientModule::loop()
{
    tick(millis());
    vTaskDelay(pdMS_TO_TICKS(20));
}

bool FlowConnectDisplayUdpClientModule::begin()
{
    if (!cachedDisplayIdentityLoaded_) loadCachedDisplayIdentity_();
    if (!nextion_.begin()) return false;
    if (!nextionReadyLogged_) {
        LOGI("FCD Nextion UART ready rx=%d tx=%d baud=%lu",
             (int)Board::SerialMap::hmiRxPin(),
             (int)Board::SerialMap::hmiTxPin(),
             (unsigned long)Board::SerialMap::hmiBaud());
        nextionReadyLogged_ = true;
        nextionProbeStartedMs_ = millis();
        // Keep the first successful UART identification across sleep and reboot.
        if (nextion_.hasDisplayIdentity()) rememberDetectedDisplayIdentity_();
    }
    if (nextion_.hasResponded() && !nextionDetectedLogged_) {
        LOGI("FCD Nextion detected on UART (sleeping=%u)", nextion_.isSleeping() ? 1U : 0U);
        nextionDetectedLogged_ = true;
    }
    if (!flowConnectInitialized_) {
        if (!nextion_.isSleeping()) {
            setFlowConnectionVisible_(false, "boot", true);
        }
        flowConnectInitialized_ = true;
    }
    if (started_) return true;
    if (!wifiConnected_()) return true;

    if (!udp_.begin(HMI_UDP_PORT)) {
        LOGW("FCD UDP begin failed port=%u", (unsigned)HMI_UDP_PORT);
        return false;
    }
    started_ = true;
    discoveryStartedMs_ = millis();
    // Send discovery on the first tick, including after Wi-Fi reconnect.
    lastHelloMs_ = discoveryStartedMs_ - HelloPeriodMs;
    discoveryWarningLogged_ = false;
    LOGI("FCD UDP listening port=%u; broadcasting Hello", (unsigned)HMI_UDP_PORT);
    return true;
}

void FlowConnectDisplayUdpClientModule::tick(uint32_t nowMs)
{
    if (!nextionMutex_) return;
    // A Nextion TFT OTA holds the UART mutex for the full upload. Keep UDP
    // Ping/Pong alive without accessing the UART or processing UI packets.
    if (xSemaphoreTake(nextionMutex_, pdMS_TO_TICKS(20)) != pdTRUE) {
        if (started_ && linked_ && wifiConnected_()) sendPing_(millis());
        return;
    }
    struct MutexRelease {
        SemaphoreHandle_t mutex;
        ~MutexRelease() { xSemaphoreGive(mutex); }
    } mutexRelease{nextionMutex_};

    nowMs = millis();
    // ESP32 OTA owns the display: keep UDP presence, but do not render
    // incoming status/touches or let periodic UART writes overwrite the text.
    if (firmwareUpdateScreenActive_) {
        if ((uint32_t)(nowMs - firmwareUpdateScreenWakeMs_) >= 15000U) {
            firmwareUpdateScreenWakeMs_ = nowMs;
            (void)nextion_.wakeFromSleep();
        }
        if (started_ && linked_ && wifiConnected_()) sendPing_(nowMs);
        return;
    }
    // Do not send periodic HMI commands while the panel executes 'rest'.
    // The ESP32, UDP connection and Wi-Fi remain active throughout.
    if (nextionRestartQuietUntilMs_ != 0U) {
        if ((int32_t)(nowMs - nextionRestartQuietUntilMs_) < 0) {
            if (started_ && linked_ && wifiConnected_()) sendPing_(nowMs);
            return;
        }
        nextionRestartQuietUntilMs_ = 0U;
        sleepTimeoutApplied_ = false;
        lastPageProbeMs_ = 0U;
        lastHomeRefreshRequestMs_ = 0U;
        requestFullRefresh_("nextion-web-restart", true);
    }
    serviceWifiFactoryReset_(nowMs);
    if (!begin()) return;
    nextion_.tick(nowMs);
    serviceWifiFactoryReset_(nowMs);
    probeNextionPresence_(nowMs);

    if (!wifiConnected_()) {
        // The socket can stay bound to the old interface after Wi-Fi loss.
        // Recreate it as soon as the network comes back.
        if (started_) {
            udp_.stop();
            started_ = false;
            LOGW("FCD UDP socket stopped because Wi-Fi is offline");
        }
        if (linked_) {
            handleLinkLost_();
        } else if (!nextion_.isSleeping()) {
            setFlowConnectionVisible_(false, "wifi-offline");
        }
        return;
    }
    if (!started_) return;

    readUdp_(nowMs);
    if (linked_) sendFirmwareInfo_(nowMs);
    if (!linked_ && !discoveryWarningLogged_ &&
        (int32_t)(nowMs - discoveryStartedMs_) >= 15000) {
        LOGW("FCD no FlowIO Welcome received; check UDP port %u, same LAN/broadcast domain and token",
             (unsigned)HMI_UDP_PORT);
        discoveryWarningLogged_ = true;
    }
    servicePendingAck_(nowMs);
    serviceConfigRendering_(nowMs);
    if (inputLocked_ && (int32_t)(nowMs - inputLockedAtMs_) > (int32_t)InputLockMaxMs) {
        LOGW("FCD Nextion touch lock watchdog expired");
        configBatchActive_ = false;
        configRenderPending_ = false;
        configValuesPending_ = false;
        setInputLocked_(false, "watchdog", nowMs);
    }

    const bool nextionSleeping = nextion_.isSleeping();
    if (!linked_) {
        if (nextionSleeping) {
            pollNextion_();
            if (!nextion_.isSleeping()) {
                sendHello_(nowMs, true);
                return;
            }
            if ((uint32_t)(nowMs - lastHelloMs_) >= SleepHelloPeriodMs) {
                sendHello_(nowMs, true);
            }
        } else {
            sendHello_(nowMs);
        }
    } else {
        if (nextionSleeping) {
            pollNextion_();
            serviceEventTx_();
            // The Nextion UART is asleep, but the paired ESP32 is online:
            // retry cached identity metadata until Flow.io ACKs it.
            serviceIdentityReport_(nowMs);
            // Flow.io may have rebooted while the UDP heartbeat continued.
            // Reauthenticate and reannounce metadata periodically in sleep.
            if ((uint32_t)(nowMs - lastHelloMs_) >= VersionRecheckPeriodMs) {
                sendHello_(nowMs, true);
            }
            sendPing_(nowMs, SleepPingPeriodMs);
            if ((uint32_t)(nowMs - lastSeenMs_) > SleepLinkTimeoutMs) {
                handleLinkLost_();
            }
            return;
        }
        const bool versionProbeSafe = !inputLocked_ &&
                                      !configPageActive_ &&
                                      !configRenderPending_ &&
                                      !configValuesPending_;
        if (versionProbeSafe && !nextion_.hasDisplayVersion()) {
            probeNextionVersion_(nowMs);
        }
        // Preserve the last known identity in sleep, but revalidate over
        // UART after wake and occasionally while awake/idle. A cached identity
        // is never sufficient for an OTA preflight.
        const bool periodicIdentityCheck =
            nextion_.hasDisplayIdentity() && lastIdentityVerifiedMs_ != 0U &&
            (uint32_t)(nowMs - lastIdentityVerifiedMs_) >= IdentityRecheckPeriodMs;
        const bool forceIdentityCheck = identityRefreshPending_ || periodicIdentityCheck;
        if (versionProbeSafe &&
            (!nextion_.hasDisplayIdentity() || forceIdentityCheck) &&
            (lastIdentityProbeMs_ == 0U ||
             (uint32_t)(nowMs - lastIdentityProbeMs_) >= IdentityProbeRetryMs)) {
            lastIdentityProbeMs_ = nowMs;
            if (nextion_.detectDisplayIdentity(0U, forceIdentityCheck)) {
                rememberDetectedDisplayIdentity_();
                identityRefreshPending_ = false;
                identityReportPending_ = true;
                identityPendingSeq_ = 0U;
                lastIdentityReportMs_ = 0U;
                LOGI("FCD Nextion physical identity confirmed model=%s",
                     nextion_.displayIdentity().model);
            } else if (forceIdentityCheck) {
                // Keep the cached label for display; do not treat it as a
                // verified physical model for an OTA request.
                LOGW("FCD Nextion identity refresh failed; OTA requires live UART validation");
            }
        }
        serviceIdentityReport_(nowMs);
        if (versionProbeSafe && (uint32_t)(nowMs - lastHelloMs_) >= VersionRecheckPeriodMs) {
            sendHello_(nowMs, true);
        }
        sendPing_(nowMs);
        pollNextion_();
        servicePageProbe_(nowMs);
        serviceEventTx_();
        if ((uint32_t)(nowMs - lastSeenMs_) > LinkTimeoutMs) {
            handleLinkLost_();
        }
    }
}


bool FlowConnectDisplayUdpClientModule::getPairedFlowioIp_(char* out, size_t outLen) const
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    if (!started_ || !linked_ || !wifiConnected_() || flowIp_[0] == 0U) return false;
    const int n = snprintf(out, outLen, "%u.%u.%u.%u",
        (unsigned)flowIp_[0], (unsigned)flowIp_[1],
        (unsigned)flowIp_[2], (unsigned)flowIp_[3]);
    return n > 0 && (size_t)n < outLen;
}

bool FlowConnectDisplayUdpClientModule::restartNextion_()
{
    // Never race an in-progress .tft upload or the ESP32 OTA overlay.
    if (!nextionMutex_ ||
        xSemaphoreTake(nextionMutex_, pdMS_TO_TICKS(80)) != pdTRUE) {
        LOGW("FCD Nextion web restart rejected: UART mutex busy");
        return false;
    }
    const bool allowed = !firmwareUpdateScreenActive_ && !wifiFactoryResetPending_;
    bool sent = false;
    if (allowed && nextion_.wakeFromSleep()) {
        delay(100U);
        sent = nextion_.restartDisplay();
    }
    if (sent) {
        nextionRestartQuietUntilMs_ = millis() + 1500U;
        lastFlowConnectPage_ = 0xFFU;
        configPageActive_ = false;
        configBatchActive_ = false;
        configRenderPending_ = false;
        configValuesPending_ = false;
        inputLocked_ = false;
        LOGI("FCD Nextion web restart: UART 'rest' sent, ESP32 stays running");
    } else {
        LOGW("FCD Nextion web restart rejected: OTA active or UART unavailable");
    }
    xSemaphoreGive(nextionMutex_);
    return sent;
}

bool FlowConnectDisplayUdpClientModule::setFirmwareUpdateScreen_(bool active)
{
    if (!nextionMutex_ ||
        xSemaphoreTake(nextionMutex_, pdMS_TO_TICKS(900)) != pdTRUE) {
        LOGW("FCD ESP32 OTA overlay: UART busy");
        return false;
    }
    bool ok = true;
    if (active && !firmwareUpdateScreenActive_) {
        ok = nextion_.showFirmwareUpdateScreen(true);
        if (ok) {
            firmwareUpdateScreenActive_ = true;
            firmwareUpdateScreenWakeMs_ = millis();
        }
        LOGI("FCD ESP32 OTA overlay start ok=%u", ok ? 1U : 0U);
    } else if (!active && firmwareUpdateScreenActive_) {
        ok = nextion_.restoreFirmwareUpdateScreen();
        firmwareUpdateScreenActive_ = false;
        firmwareUpdateScreenWakeMs_ = 0U;
        requestFullRefresh_("esp32-ota-aborted", true);
        LOGI("FCD ESP32 OTA overlay restore ok=%u", ok ? 1U : 0U);
    }
    xSemaphoreGive(nextionMutex_);
    return ok;
}

bool FlowConnectDisplayUdpClientModule::getNextionDisplayIdentity_(HmiDisplayIdentity* out)
{
    if (!out) return false;

    // Model identity describes the physical Nextion, not the TFT software.
    // Once "connect" confirms a model during THIS ESP32 boot, a TFT update
    // can clear the driver's parser/version state without erasing that fact.
    // Avoid grabbing the busy UART mutex just to read the verified record.
    // The persistent NVS/UDP identity is NEVER an OTA authorization source.
    portENTER_CRITICAL(&verifiedIdentityMux_);
    const bool previouslyVerified = verifiedIdentity_.read(*out);
    portEXIT_CRITICAL(&verifiedIdentityMux_);
    if (previouslyVerified) {
        LOGI("FCD Nextion OTA preflight model=%s source=this_boot_uart_session",
             out->model);
        return true;
    }

    if (!nextionMutex_ ||
        xSemaphoreTake(nextionMutex_, pdMS_TO_TICKS(1200)) != pdTRUE) {
        LOGW("FCD Nextion OTA preflight deferred: UART mutex busy; no this-boot identity yet");
        return false;
    }

    // No successful physical UART identity has been recorded this boot.
    // Probe the actual screen, not an old model from NVS or Flow.io.
    bool verified = nextion_.hasDisplayIdentity();
    if (verified) {
        rememberDetectedDisplayIdentity_();
    } else {
        for (uint8_t attempt = 0U; attempt < 3U && !verified; ++attempt) {
            const bool wakeSent = nextion_.wakeFromSleep();
            if (wakeSent) {
                delay(150U);
                verified = nextion_.detectDisplayIdentity(1200U, true);
            }
            if (!verified) {
                LOGW("FCD Nextion OTA initial identity attempt=%u/3 wake=%u failed",
                     (unsigned)(attempt + 1U), wakeSent ? 1U : 0U);
                if (attempt + 1U < 3U) delay(150U);
            }
        }
        if (verified) {
            rememberDetectedDisplayIdentity_();
            identityRefreshPending_ = false;
            identityReportPending_ = true;
            identityPendingSeq_ = 0U;
            lastIdentityReportMs_ = 0U;
        }
    }

    // Only the independently tracked identity, validated against supported
    // physical models by rememberDetectedDisplayIdentity_(), permits an OTA.
    portENTER_CRITICAL(&verifiedIdentityMux_);
    const bool accepted = verifiedIdentity_.read(*out);
    portEXIT_CRITICAL(&verifiedIdentityMux_);
    if (!accepted) {
        identityRefreshPending_ = true;
        lastIdentityProbeMs_ = 0U;
        LOGW("FCD Nextion OTA denied: no physical UART identity detected this boot (rx=%d tx=%d baud=%lu responded=%u hmi_version=%s)",
             (int)Board::SerialMap::hmiRxPin(), (int)Board::SerialMap::hmiTxPin(),
             (unsigned long)Board::SerialMap::hmiBaud(),
             nextion_.hasResponded() ? 1U : 0U,
             nextion_.hasDisplayVersion() ? nextion_.displayVersion() : "unknown");
    } else {
        LOGI("FCD Nextion OTA preflight model=%s source=fresh_uart", out->model);
    }
    xSemaphoreGive(nextionMutex_);
    return accepted;
}

bool FlowConnectDisplayUdpClientModule::uploadNextionFirmware_(size_t imageSize,
                                                               HmiFirmwareReadCallback read,
                                                               void* readCtx)
{
    if (!nextionMutex_ || !read || xSemaphoreTake(nextionMutex_, portMAX_DELAY) != pdTRUE) return false;
    LOGI("Nextion TFT upload started size=%lu", (unsigned long)imageSize);
    // The local sleep flag can lag behind UART sleep events. Explicit TFT
    // update always wakes the physical display, without re-querying its
    // already verified model.
    const bool awake = nextion_.wakeFromSleep();
    if (awake) delay(120U);
    sleepTimeoutApplied_ = false;
    const bool ok = awake && nextion_.uploadFirmware(imageSize, read, readCtx);
    if (!ok) LOGE("Nextion TFT UART failed stage=%s", nextion_.uploadFailure() ? nextion_.uploadFailure() : "unknown");
    LOGI("Nextion TFT upload finished ok=%u command_baud=%lu",
         ok ? 1U : 0U, (unsigned long)nextion_.lastUploadCommandBaud());
    xSemaphoreGive(nextionMutex_);
    return ok;
}

void FlowConnectDisplayUdpClientModule::probeNextionPresence_(uint32_t nowMs)
{
    if (!nextion_.hasResponded() &&
        (uint32_t)(nowMs - nextionLastProbeMs_) >= VersionProbeRetryMs) {
        nextionLastProbeMs_ = nowMs;
        (void)nextion_.refreshSleepState(180U);
    }

    if (nextion_.hasResponded() && !nextionDetectedLogged_) {
        LOGI("FCD Nextion detected on UART (sleeping=%u)", nextion_.isSleeping() ? 1U : 0U);
        nextionDetectedLogged_ = true;
        return;
    }

    if (!nextion_.hasResponded() && !nextionProbeTimeoutLogged_ &&
        (int32_t)(nowMs - nextionProbeStartedMs_) >= 10000) {
        LOGW("FCD no Nextion response on UART RX=%d TX=%d baud=%lu; check power, common GND and TX/RX wiring",
             (int)Board::SerialMap::hmiRxPin(),
             (int)Board::SerialMap::hmiTxPin(),
             (unsigned long)Board::SerialMap::hmiBaud());
        nextionProbeTimeoutLogged_ = true;
    }
}

void FlowConnectDisplayUdpClientModule::sendHello_(uint32_t nowMs, bool force)
{
    if (!force && (uint32_t)(nowMs - lastHelloMs_) < HelloPeriodMs) return;
    lastHelloMs_ = nowMs;
    probeNextionVersion_(nowMs, force);

    HmiUdpHelloPayload payload{};
    payload.tokenCrc = hmiUdpTokenCrc(cfgData_.token);
    payload.displayFw = 1U;
    payload.protoVersion = HMI_UDP_VERSION;
    if (nextion_.hasDisplayVersion()) {
        strncpy(payload.nextionVersion, nextion_.displayVersion(), sizeof(payload.nextionVersion) - 1U);
        payload.nextionVersion[sizeof(payload.nextionVersion) - 1U] = '\0';
        payload.flags |= HMI_UDP_HELLO_FLAG_NEXTION_VERSION_VALID;
    }
    if (nextion_.isSleeping()) {
        payload.flags |= HMI_UDP_HELLO_FLAG_NEXTION_SLEEPING;
    }

    size_t packetLen = 0;
    if (!hmiUdpBuildPacket(txBuf_,
                           sizeof(txBuf_),
                           packetLen,
                           HmiUdpMsgType::Hello,
                           txSeq_++,
                           lastRxSeq_,
                           0U,
                           &payload,
                           sizeof(payload))) {
        return;
    }
    const IPAddress targetIp = linked_ ? flowIp_ : IPAddress(255, 255, 255, 255);
    const uint16_t targetPort = linked_ ? flowPort_ : HMI_UDP_PORT;
    if (!udp_.beginPacket(targetIp, targetPort)) return;
    udp_.write(txBuf_, packetLen);
    udp_.endPacket();
    // Only one extra small datagram at the existing 60-second forced Hello.
    if (linked_ && force) (void)sendDisplayIdentity_();
}

bool FlowConnectDisplayUdpClientModule::sendDisplayIdentity_()
{
    if (!linked_) return false;
    // Flow.io uses this report for selecting/authorizing an OTA. NEVER
    // advertise the NVS model hint as physically detected after an ESP32
    // reboot: it can make the UI offer an OTA that our HTTP preflight denies
    // with 503. A model verified by UART THIS boot remains valid during sleep
    // and after the driver's volatile state is reset by TFT flashing.
    HmiDisplayIdentity physical{};
    portENTER_CRITICAL(&verifiedIdentityMux_);
    const bool verified = verifiedIdentity_.read(physical);
    portEXIT_CRITICAL(&verifiedIdentityMux_);
    if (!verified) return false;
    HmiUdpDisplayIdentityPayload payload{};
    strncpy(payload.model, physical.model, sizeof(payload.model) - 1U);
    strncpy(payload.compatibility, physical.compatibility, sizeof(payload.compatibility) - 1U);
    payload.deviceFirmwareVersion = physical.deviceFirmwareVersion;
    payload.touchType = static_cast<uint8_t>(physical.touchType);
    // The local send succeeding does not mean Flow.io received the model.
    // Request an ACK and keep retrying while online, including in sleep.
    const uint16_t seq = txSeq_;
    if (!sendPacket_(HmiUdpMsgType::DisplayIdentity, &payload, sizeof(payload),
                     HMI_UDP_FLAG_ACK_REQUIRED)) return false;
    identityReportPending_ = true;
    identityPendingSeq_ = seq;
    lastIdentityReportMs_ = millis();
    return true;
}

void FlowConnectDisplayUdpClientModule::serviceIdentityReport_(uint32_t nowMs)
{
    if (!linked_ || !identityReportPending_) return;
    if (identityPendingSeq_ != 0U &&
        (uint32_t)(nowMs - lastIdentityReportMs_) < IdentityAckRetryMs) return;
    (void)sendDisplayIdentity_();
}

// NVS holds a *hint* for the user interface, not OTA authorization. Persist
// only an identity obtained through a successful physical UART query.
void FlowConnectDisplayUdpClientModule::loadCachedDisplayIdentity_()
{
    cachedDisplayIdentityLoaded_ = true;
    Preferences store;
    if (!store.begin("fcd-nextion", true)) return;
    char model[HMI_DISPLAY_MODEL_TEXT_MAX]{};
    const size_t size = store.getString("model", model, sizeof(model));
    store.end();
    HmiDisplayIdentity parsed{};
    if (size == 0U || size >= sizeof(model) ||
        !parseNextionDisplayModel(model, parsed)) return;
    const bool supported =
        strcmp(parsed.compatibility, "NX4832K035_011") == 0 ||
        strcmp(parsed.compatibility, "NX8048P050_011") == 0 ||
        strcmp(parsed.compatibility, "NX8048P070_011") == 0;
    if (!supported) return;
    cachedDisplayIdentity_ = parsed;
    cachedDisplayIdentityKnown_ = true;
    LOGI("FCD restored cached Nextion model=%s (OTA still requires UART confirmation)",
         parsed.model);
}

void FlowConnectDisplayUdpClientModule::rememberDetectedDisplayIdentity_()
{
    if (!nextion_.hasDisplayIdentity()) return;
    const HmiDisplayIdentity& physical = nextion_.displayIdentity();
    const bool supported =
        strcmp(physical.compatibility, "NX4832K035_011") == 0 ||
        strcmp(physical.compatibility, "NX8048P050_011") == 0 ||
        strcmp(physical.compatibility, "NX8048P070_011") == 0;
    if (!supported) return;
    // A real UART "connect" result is authoritative until THIS ESP32 reboots,
    // including across TFT uploads that reset the Nextion driver's parser.
    portENTER_CRITICAL(&verifiedIdentityMux_);
    (void)verifiedIdentity_.rememberPhysical(physical);
    portEXIT_CRITICAL(&verifiedIdentityMux_);
    // A newly identified 3.5-inch screen must not show the redundant link glyph.
    if (nextion_.isHomePage()) setFlowConnectionVisible_(linked_, "identity-confirmed", true);
    const bool changed = !cachedDisplayIdentityKnown_ ||
        strcmp(cachedDisplayIdentity_.model, physical.model) != 0;
    cachedDisplayIdentity_ = physical;
    cachedDisplayIdentityKnown_ = true;
    lastIdentityVerifiedMs_ = millis();
    if (!changed) return;
    Preferences store;
    if (store.begin("fcd-nextion", false)) {
        const size_t written = store.putString("model", physical.model);
        if (written != strlen(physical.model)) {
            LOGW("FCD Nextion NVS identity cache write failed");
        }
        store.end();
    } else {
        LOGW("FCD Nextion NVS identity cache unavailable");
    }
    identityReportPending_ = true;
    identityPendingSeq_ = 0U;
    lastIdentityReportMs_ = 0U;
    LOGI("FCD physical Nextion model=%s compatibility=%s (cache refreshed)",
         physical.model, physical.compatibility);
}

void FlowConnectDisplayUdpClientModule::probeNextionVersion_(uint32_t nowMs, bool force)
{
    if (nextion_.isSleeping()) return;
    const bool hadVersion = nextion_.hasDisplayVersion();
    char previousVersion[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    if (hadVersion) {
        strncpy(previousVersion, nextion_.displayVersion(), sizeof(previousVersion) - 1U);
        previousVersion[sizeof(previousVersion) - 1U] = '\0';
    }
    const uint32_t period = hadVersion ? VersionRecheckPeriodMs : VersionProbeRetryMs;
    if (!force && (uint32_t)(nowMs - lastVersionProbeMs_) < period) return;
    lastVersionProbeMs_ = nowMs;
    // Never flush the Nextion UART on every 1-second UDP Hello.
    if (!nextion_.hasDisplayIdentity() && nextion_.detectDisplayIdentity()) {
        rememberDetectedDisplayIdentity_();
    }

    if (nextion_.detectDisplayVersion(0U, force || hadVersion)) {
        const char* currentVersion = nextion_.displayVersion();
        if (!hadVersion || strcmp(currentVersion, previousVersion) != 0) {
            LOGI("FCD Nextion version=%s", currentVersion);
        }
    } else if (force) {
        LOGD("FCD Nextion version not available yet");
    }
}

void FlowConnectDisplayUdpClientModule::sendFirmwareInfo_(uint32_t nowMs, bool force)
{
    if (!linked_ || (!force && (uint32_t)(nowMs - lastFirmwareInfoMs_) < FirmwareInfoPeriodMs)) return;
    HmiUdpFirmwareInfoPayload info{};
    strncpy(info.version, FirmwareVersion::Full, sizeof(info.version) - 1U);
    info.version[sizeof(info.version) - 1U] = '\0';
    if (sendPacket_(HmiUdpMsgType::FirmwareInfo, &info, sizeof(info))) {
        lastFirmwareInfoMs_ = nowMs;
    }
}

void FlowConnectDisplayUdpClientModule::sendPing_(uint32_t nowMs, uint32_t periodMs)
{
    if ((uint32_t)(nowMs - lastPingMs_) < periodMs) return;
    lastPingMs_ = nowMs;
    (void)sendPacket_(HmiUdpMsgType::Ping, nullptr, 0U);
}

void FlowConnectDisplayUdpClientModule::readUdp_(uint32_t nowMs)
{
    int packetSize = udp_.parsePacket();
    while (packetSize > 0) {
        if (packetSize <= (int)sizeof(rxBuf_)) {
            const int len = udp_.read(rxBuf_, sizeof(rxBuf_));
            const HmiUdpHeader* header = nullptr;
            const uint8_t* payload = nullptr;
            if (len > 0 && hmiUdpValidatePacket(rxBuf_, (size_t)len, header, payload)) {
                const IPAddress source = udp_.remoteIP();
                // Once paired, ignore valid-CRC packets from foreign hosts.
                // Otherwise they could alter the IP trusted by embedded OTA.
                if (!linked_ || source == flowIp_) {
                    flowIp_ = source;
                    flowPort_ = udp_.remotePort();
                    handlePacket_(*header, payload, nowMs);
                }
            }
        } else {
            while (udp_.available() > 0) (void)udp_.read();
        }
        packetSize = udp_.parsePacket();
    }
}

void FlowConnectDisplayUdpClientModule::handlePacket_(const HmiUdpHeader& header, const uint8_t* payload, uint32_t nowMs)
{
    lastRxSeq_ = header.seq;
    markSeen_(nowMs);
    const HmiUdpMsgType msgType = (HmiUdpMsgType)header.type;
    const bool nextionSleeping = nextion_.isSleeping();
    LOGD("flow.io -> FCD msg=%s seq=%u ack=%u flags=0x%02X len=%u",
         msgTypeName_(msgType),
         (unsigned)header.seq,
         (unsigned)header.ack,
         (unsigned)header.flags,
         (unsigned)header.len);
    // For HomeStateBits ACK means the value reached the Nextion UART,
    // not merely that the UDP datagram arrived. Its ACK is sent below,
    // after application, so a failed serial write can be retried.
    if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U &&
        msgType != HmiUdpMsgType::HomeStateBits &&
        msgType != HmiUdpMsgType::SleepTimeout) {
        const bool ackSent = sendAck_(header.seq);
        LOGI("FCD -> flow.io ACK for %s seq=%u sent=%u",
             msgTypeName_(msgType),
             (unsigned)header.seq,
             ackSent ? 1U : 0U);
    }
    if ((header.flags & HMI_UDP_FLAG_IS_ACK) != 0U || msgType == HmiUdpMsgType::Ack) {
        lastAck_ = header.ack;
        if (identityReportPending_ && identityPendingSeq_ != 0U &&
            header.ack == identityPendingSeq_) {
            identityReportPending_ = false;
            identityPendingSeq_ = 0U;
            LOGD("FCD Nextion identity acknowledged by Flow.io");
        }
        LOGI("flow.io -> FCD ACK seq=%u ack=%u pending=%s seq=%u match=%u",
             (unsigned)header.seq,
             (unsigned)header.ack,
             pendingLen_ > 0U ? msgTypeName_(pendingType_) : "none",
             (unsigned)pendingSeq_,
             pendingLen_ > 0U && header.ack == pendingSeq_ ? 1U : 0U);
        if (pendingLen_ > 0 && header.ack == pendingSeq_) {
            LOGD("FCD %s ACK received seq=%u attempts=%u",
                 msgTypeName_(pendingType_),
                 (unsigned)pendingSeq_,
                 (unsigned)pendingAttempts_);
            pendingLen_ = 0;
            pendingType_ = HmiUdpMsgType::Error;
            pendingAttempts_ = 0;
        }
        return;
    }

    if (nextionSleeping &&
        msgType != HmiUdpMsgType::Welcome &&
        msgType != HmiUdpMsgType::Pong &&
        msgType != HmiUdpMsgType::FullRefresh &&
        msgType != HmiUdpMsgType::SleepTimeout) {
        LOGD("FCD ignore %s while Nextion is sleeping", msgTypeName_(msgType));
        return;
    }

    switch (msgType) {
        case HmiUdpMsgType::Welcome: {
            if (header.len != sizeof(HmiUdpWelcomePayload) || !payload) return;
            const auto* welcome = reinterpret_cast<const HmiUdpWelcomePayload*>(payload);
            const bool wasLinked = linked_;
            linked_ = welcome->accepted != 0U;
            lostShown_ = false;
            if (linked_) {
                if (!nextionSleeping) {
                    setFlowConnectionVisible_(true, "welcome");
                    (void)nextion_.publishHomeText(HmiHomeTextField::ErrorMessage, "");
                }
                if (!wasLinked) {
                    sendFirmwareInfo_(nowMs, true);
                    LOGI("FCD linked to flow.io proto=%u fw=%u", (unsigned)welcome->protoVersion, (unsigned)welcome->flowFw);
                    // A newly accepted link gets its Nextion hardware identity
                    // immediately, without growing or changing the v7 Hello.
                    identityReportPending_ = true;
                    identityPendingSeq_ = 0U;
                    lastIdentityReportMs_ = 0U;
                    (void)sendDisplayIdentity_();
                    if (!nextionSleeping) {
                        // Reannounce the already-known page on each new UDP link.
                        // A Nextion page report is edge-triggered and the Home
                        // event may have been consumed before pairing completed.
                        uint8_t page = 0xFFU;
                        if (nextion_.isHomePage() && nextion_.currentPage(page)) {
                            HmiEvent home{};
                            home.type = HmiEventType::Home;
                            home.pageId = page;
                            if (!enqueueEvent_(home)) {
                                LOGW("FCD Home reannouncement queue full");
                            } else {
                                LOGI("FCD reannounced active Home page=%u after Welcome",
                                     (unsigned)page);
                            }
                        }
                        requestFullRefresh_("welcome");
                    }
                }
            } else {
                if (!nextionSleeping) {
                    setFlowConnectionVisible_(false, "welcome-rejected");
                }
            }
            break;
        }
        case HmiUdpMsgType::Pong:
            break;
        case HmiUdpMsgType::HomeText: {
            if (configPageActive_ || nextion_.isConfigPage()) {
                LOGD("FCD ignore HomeText while Config page is active");
                break;
            }
            if (header.len != sizeof(HmiUdpHomeTextPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpHomeTextPayload*>(payload);
            const bool sent = nextion_.publishHomeText((HmiHomeTextField)p->field, p->text);
            if (!sent) LOGW("FCD Nextion HomeText UART send failed field=%u", (unsigned)p->field);
            else LOGD("FCD Nextion HomeText UART sent field=%u", (unsigned)p->field);
            break;
        }
        case HmiUdpMsgType::HomeGauge: {
            if (configPageActive_ || nextion_.isConfigPage()) {
                LOGD("FCD ignore HomeGauge while Config page is active");
                break;
            }
            if (header.len != sizeof(HmiUdpHomeGaugePayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpHomeGaugePayload*>(payload);
            const bool sent = nextion_.publishHomeGaugePercent((HmiHomeGaugeField)p->field, p->percent);
            if (!sent) LOGW("FCD Nextion HomeGauge UART send failed field=%u", (unsigned)p->field);
            else LOGD("FCD Nextion HomeGauge UART sent field=%u", (unsigned)p->field);
            break;
        }
        case HmiUdpMsgType::HomeV2Needles: {
            if (configPageActive_ || nextion_.isConfigPage()) {
                LOGD("FCD ignore HomeV2Needles while Config page is active");
                break;
            }
            if (header.len != sizeof(HmiUdpHomeV2NeedlesPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpHomeV2NeedlesPayload*>(payload);
            NextionV2NeedlePublish publish{};
            publish.ph = (p->flags & HMI_UDP_V2_NEEDLE_PH) != 0U;
            publish.orp = (p->flags & HMI_UDP_V2_NEEDLE_ORP) != 0U;
            publish.psi = (p->flags & HMI_UDP_V2_NEEDLE_PSI) != 0U;
            publish.phNeedle = p->phNeedle;
            publish.orpNeedle = p->orpNeedle;
            publish.psiNeedle = p->psiNeedle;
            (void)nextion_.publishV2Needles(publish);
            break;
        }
        case HmiUdpMsgType::SleepTimeout: {
            if (!linked_ || header.len != sizeof(HmiUdpSleepTimeoutPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpSleepTimeoutPayload*>(payload);
            if (!sleepTimeoutApplied_ || appliedSleepTimeout_ != p->seconds) {
                sleepTimeoutApplied_ = nextion_.configureSleep(p->seconds, true, false);
                if (!sleepTimeoutApplied_) break;
                appliedSleepTimeout_ = p->seconds;
            }
            if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U)
                (void)sendAck_(header.seq);
            break;
        }
        case HmiUdpMsgType::HomeStateBits: {
            if (header.len != sizeof(HmiUdpStateBitsPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpStateBitsPayload*>(payload);
            nextion_.cacheHomeSkin(p->stateBits);
            if (configPageActive_ || nextion_.isConfigPage()) {
                // Home is deliberately not painted while the Config page is
                // active. ACK this intentional suppression, then rely on the
                // existing FullRefresh requested whenever Home is re-entered.
                LOGD("FCD defer HomeStateBits until returning Home");
                if (!nextion_.syncCachedHomeSkin()) break;
                if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U)
                    (void)sendAck_(header.seq);
                break;
            }
            // The screen is physically attached to this ESP32: show this
            // Wi-Fi station's RSSI, not the RSSI measured on distant Flow.io.
            // Override ONLY bits 16..18; all actions/modes/MQTT state retain
            // their original Flow.io meanings and UDP v7 stays unchanged.
            const bool localWifiConnected = wifiConnected_();
            const uint32_t displayBits = HmiWifiRssi::withRssi(
                p->stateBits, localWifiConnected,
                localWifiConnected ? (int32_t)WiFi.RSSI() : -127);
            const bool applied = nextion_.publishHomeStateBits(displayBits);
            if (!applied) {
                // Keep the reliable sender's packet pending. A retry will
                // restore the running motor once the UART is responsive.
                LOGW("FCD HomeStateBits UART apply failed, requesting UDP retry bits=0x%08lX",
                     (unsigned long)displayBits);
                break;
            }
            LOGD("FCD apply HomeStateBits local_wifi_rssi=%ld displayBits=0x%08lX",
                 (long)(localWifiConnected ? WiFi.RSSI() : -127),
                 (unsigned long)displayBits);
            if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U)
                (void)sendAck_(header.seq);
            break;
        }
        case HmiUdpMsgType::HomeAlarmBits: {
            if (configPageActive_ || nextion_.isConfigPage()) {
                LOGD("FCD ignore HomeAlarmBits while Config page is active");
                break;
            }
            if (header.len != sizeof(HmiUdpAlarmBitsPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpAlarmBitsPayload*>(payload);
            (void)nextion_.publishHomeAlarmBits(p->alarmBits);
            break;
        }
        case HmiUdpMsgType::ConfigViewSnapshot: {
            if (header.len != sizeof(HmiUdpConfigViewSnapshotPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpConfigViewSnapshotPayload*>(payload);
            if (!configPageActive_ && nextion_.isHomePage()) break;
            uint8_t activePageId = 0xFFU;
            const bool hasActivePageId = nextion_.currentPage(activePageId);
            const bool cachedViewMatchesPage = configViewCacheValid_ &&
                                               hasActivePageId &&
                                               configViewCachePageId_ == activePageId;
            resetConfigView_();
            configView_.pageIndex = p->page > 0U ? (uint8_t)(p->page - 1U) : 0U;
            configView_.pageCount = p->pageCount;
            configView_.rowCountOnPage = p->rowCount;
            configView_.contextRef = p->contextRef;
            configView_.canHome = (p->flags & HMI_UDP_CONFIG_VIEW_CAN_HOME) != 0U;
            configView_.canBack = (p->flags & HMI_UDP_CONFIG_VIEW_CAN_BACK) != 0U;
            configView_.canValidate = (p->flags & HMI_UDP_CONFIG_VIEW_CAN_VALIDATE) != 0U;
            configView_.isHome = (p->flags & HMI_UDP_CONFIG_VIEW_IS_HOME) != 0U;
            configView_.mode = p->mode == (uint8_t)ConfigMenuMode::Edit ? ConfigMenuMode::Edit : ConfigMenuMode::Browse;
            copyText_(configView_.breadcrumb, sizeof(configView_.breadcrumb), p->title);
            for (uint8_t i = 0; i < HMI_UDP_CONFIG_SNAPSHOT_ROWS; ++i) {
                const HmiUdpConfigRowPayload& src = p->rows[i];
                const uint8_t rowIndex = src.row < ConfigMenuModel::RowsPerPage ? src.row : i;
                if (rowIndex >= ConfigMenuModel::RowsPerPage) continue;
                ConfigMenuRowView& row = configView_.rows[rowIndex];
                row.visible = (src.flags & HMI_UDP_CONFIG_ROW_VISIBLE) != 0U;
                row.valueVisible = (src.flags & HMI_UDP_CONFIG_ROW_VALUE_VISIBLE) != 0U;
                row.editable = (src.flags & HMI_UDP_CONFIG_ROW_EDITABLE) != 0U;
                row.dirty = (src.flags & HMI_UDP_CONFIG_ROW_DIRTY) != 0U;
                row.canEnter = (src.flags & HMI_UDP_CONFIG_ROW_CAN_ENTER) != 0U;
                row.canEdit = (src.flags & HMI_UDP_CONFIG_ROW_CAN_EDIT) != 0U;
                row.widget = (ConfigMenuWidget)src.widget;
                row.editType = src.editType;
                copyText_(row.label, sizeof(row.label), src.label);
                copyText_(row.value, sizeof(row.value), src.value);
            }
            configPageActive_ = true;
            configViewCacheValid_ = hasActivePageId;
            if (hasActivePageId) configViewCachePageId_ = activePageId;
            configBatchActive_ = false;
            configRenderPending_ = false;
            configValuesPending_ = false;
            setInputLocked_(true, "config-snapshot", nowMs);
            LOGI("FCD config snapshot page=%u/%u ctxRef=%lu flags=0x%02X rows=%u mode=%s cached=%u",
                 (unsigned)p->page,
                 (unsigned)p->pageCount,
                 (unsigned long)p->contextRef,
                 (unsigned)p->flags,
                 (unsigned)p->rowCount,
                 menuModeName_(configView_.mode),
                 cachedViewMatchesPage ? 1U : 0U);
            if (cachedViewMatchesPage) {
                LOGD("FCD retained cached menu while fresh snapshot arrived pageId=%u",
                     (unsigned)activePageId);
            }
            logDisplayState_("config-snapshot", true);
            scheduleConfigRender_(nowMs, "config-snapshot");
            break;
        }
        case HmiUdpMsgType::ConfigStart: {
            if (header.len != sizeof(HmiUdpConfigStartPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpConfigStartPayload*>(payload);
            if (!configPageActive_ && nextion_.isHomePage()) break;
            configViewCacheValid_ = false;
            configViewCachePageId_ = 0xFFU;
            resetConfigView_();
            configView_.pageIndex = p->page > 0U ? (uint8_t)(p->page - 1U) : 0U;
            configView_.pageCount = p->pageCount;
            configView_.contextRef = p->contextRef;
            configView_.canHome = (p->flags & HMI_UDP_CONFIG_VIEW_CAN_HOME) != 0U;
            configView_.canBack = (p->flags & HMI_UDP_CONFIG_VIEW_CAN_BACK) != 0U;
            configView_.canValidate = (p->flags & HMI_UDP_CONFIG_VIEW_CAN_VALIDATE) != 0U;
            configView_.isHome = (p->flags & HMI_UDP_CONFIG_VIEW_IS_HOME) != 0U;
            copyText_(configView_.breadcrumb, sizeof(configView_.breadcrumb), p->title);
            configPageActive_ = true;
            configBatchActive_ = true;
            configRenderPending_ = false;
            configValuesPending_ = false;
            setInputLocked_(true, "config-batch", nowMs);
            LOGD("FCD config batch start page=%u/%u ctxRef=%lu flags=0x%02X canBack=%u title='%s'",
                 (unsigned)p->page,
                 (unsigned)p->pageCount,
                 (unsigned long)p->contextRef,
                 (unsigned)p->flags,
                 configView_.canBack ? 1U : 0U,
                 configView_.breadcrumb);
            logDisplayState_("config-start", true);
            break;
        }
        case HmiUdpMsgType::ConfigRow: {
            if (header.len != sizeof(HmiUdpConfigRowPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpConfigRowPayload*>(payload);
            if (p->row >= ConfigMenuModel::RowsPerPage) return;
            ConfigMenuRowView& row = configView_.rows[p->row];
            row.visible = (p->flags & HMI_UDP_CONFIG_ROW_VISIBLE) != 0U;
            row.valueVisible = (p->flags & HMI_UDP_CONFIG_ROW_VALUE_VISIBLE) != 0U;
            row.editable = (p->flags & HMI_UDP_CONFIG_ROW_EDITABLE) != 0U;
            row.dirty = (p->flags & HMI_UDP_CONFIG_ROW_DIRTY) != 0U;
            row.canEnter = (p->flags & HMI_UDP_CONFIG_ROW_CAN_ENTER) != 0U;
            row.canEdit = (p->flags & HMI_UDP_CONFIG_ROW_CAN_EDIT) != 0U;
            configView_.mode = (p->flags & HMI_UDP_CONFIG_MODE_EDIT) != 0U ? ConfigMenuMode::Edit : ConfigMenuMode::Browse;
            row.widget = (ConfigMenuWidget)p->widget;
            row.editType = p->editType;
            copyText_(row.label, sizeof(row.label), p->label);
            copyText_(row.value, sizeof(row.value), p->value);
            LOGD("FCD config row row=%u widget=%s editType=%u flags=0x%02X label='%s' value='%s'",
                 (unsigned)p->row,
                 widgetName_(row.widget),
                 (unsigned)row.editType,
                 (unsigned)p->flags,
                 row.label,
                 row.value);
            if (!configBatchActive_) {
                scheduleConfigValuesRefresh_(nowMs, "row-update");
                logDisplayState_("config-row-update", true);
            }
            break;
        }
        case HmiUdpMsgType::ConfigEnd: {
            if (header.len != sizeof(HmiUdpConfigEndPayload) || !payload) return;
            const auto* p = reinterpret_cast<const HmiUdpConfigEndPayload*>(payload);
            configView_.rowCountOnPage = p->rowCount;
            uint8_t activePageId = 0xFFU;
            configViewCacheValid_ = nextion_.currentPage(activePageId);
            if (configViewCacheValid_) configViewCachePageId_ = activePageId;
            configBatchActive_ = false;
            logDisplayState_("config-end", true);
            scheduleConfigRender_(nowMs, "config-end");
            break;
        }
        case HmiUdpMsgType::RtcWrite: {
            if (header.len != sizeof(HmiUdpRtcPayload) || !payload) return;
            HmiRtcDateTime rtc{};
            hmiUdpPayloadToRtc(*reinterpret_cast<const HmiUdpRtcPayload*>(payload), rtc);
            const bool ok = nextion_.writeRtc(rtc);
            LOGD("FCD apply RTC write ok=%d value=%u-%02u-%02u %02u:%02u:%02u",
                 ok ? 1 : 0,
                 (unsigned)rtc.year,
                 (unsigned)rtc.month,
                 (unsigned)rtc.day,
                 (unsigned)rtc.hour,
                 (unsigned)rtc.minute,
                 (unsigned)rtc.second);
            break;
        }
        case HmiUdpMsgType::RtcReadRequest:
            (void)sendRtcReadResponse_();
            break;
        case HmiUdpMsgType::FullRefresh:
            break;
        default:
            break;
    }
}

bool FlowConnectDisplayUdpClientModule::sendPacket_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen, uint8_t flags)
{
    if (!started_ || !wifiConnected_()) return false;
    size_t packetLen = 0;
    if (!hmiUdpBuildPacket(txBuf_, sizeof(txBuf_), packetLen, type, txSeq_++, lastRxSeq_, flags, payload, payloadLen)) {
        return false;
    }
    if (!udp_.beginPacket(flowIp_, flowPort_)) return false;
    const size_t written = udp_.write(txBuf_, packetLen);
    const int endResult = udp_.endPacket();
    const bool sent = written == packetLen && endResult == 1;
    return sent;
}

bool FlowConnectDisplayUdpClientModule::sendAck_(uint16_t seq)
{
    size_t packetLen = 0;
    if (!hmiUdpBuildPacket(txBuf_,
                           sizeof(txBuf_),
                           packetLen,
                           HmiUdpMsgType::Ack,
                           txSeq_++,
                           seq,
                           HMI_UDP_FLAG_IS_ACK,
                           nullptr,
                           0U)) {
        return false;
    }
    if (!udp_.beginPacket(flowIp_, flowPort_)) return false;
    const size_t written = udp_.write(txBuf_, packetLen);
    const int endResult = udp_.endPacket();
    const bool sent = written == packetLen && endResult == 1;
    return sent;
}

void FlowConnectDisplayUdpClientModule::pollNextion_()
{
    uint8_t drained = 0;
    HmiEvent event{};
    while (drained < 4U && nextion_.pollEvent(event)) {
        logEvent_("Nextion -> FCD", event);
        if (event.type == HmiEventType::DisplaySleep) {
            configPageActive_ = false;
            configBatchActive_ = false;
            configRenderPending_ = false;
            configValuesPending_ = false;
            pendingLen_ = 0;
            pendingAttempts_ = 0;
            inputLocked_ = false;
            if (linked_) {
                (void)enqueueEvent_(event);
            }
            ++drained;
            continue;
        }
        if (event.type == HmiEventType::DisplayWake) {
            // A sleeping display may have been physically replaced. Do not
            // promote the cached model to a fresh identity without an UART probe.
            identityRefreshPending_ = true;
            lastIdentityProbeMs_ = 0U;
            lastHomeRefreshRequestMs_ = 0;
            setFlowConnectionVisible_(linked_, "nextion-wake", true);
            if (linked_) {
                requestFullRefresh_("nextion-wake", true);
            }
            if (linked_) {
                (void)enqueueEvent_(event);
            }
            ++drained;
            continue;
        }
        if (handleLocalCommand_(event)) {
            ++drained;
            continue;
        }
        if (event.type == HmiEventType::ConfigEnter) {
            // A contextual entry restores the menu after the local keyboard,
            // even when no ConfigExit was reported while opening it.
            if (configPageActive_ && event.contextRef == 0U) {
                LOGD("FCD ignores duplicate ConfigEnter");
                ++drained;
                continue;
            }
            configPageActive_ = true;
            if (event.contextRef != 0U) {
                configView_.contextRef = event.contextRef;
                // The cached view may belong to a different branch. Wait for
                // the restored snapshot and keep accepting the following
                // RowSetText frame before the renderer locks input.
                configViewCacheValid_ = false;
            }
        } else if (event.type == HmiEventType::ConfigExit) {
            if (!configPageActive_) {
                LOGD("FCD ignores duplicate ConfigExit");
                ++drained;
                continue;
            }
            configPageActive_ = false;
            cancelConfigRendering_(millis(), "config-exit");
        }
        const bool menuEvent = isMenuEvent_(event.type);
        if (menuEvent && event.contextRef == 0U && configView_.contextRef != 0U) {
            event.contextRef = configView_.contextRef;
        }

        const bool actualHomePage = event.type == HmiEventType::Home && nextion_.isHomePage();
        if (actualHomePage) {
            sleepTimeoutApplied_ = false;
            configPageActive_ = false;
            cancelConfigRendering_(millis(), "home");
            uint8_t page = 0;
            if (nextion_.currentPage(page)) lastFlowConnectPage_ = page;
            setFlowConnectionVisible_(linked_, "nextion-home", true);
        }
        if (actualHomePage ||
            event.type == HmiEventType::ConfigExit ||
            (event.type == HmiEventType::Command && event.command == HmiCommandId::HomeSyncRequest)) {
            requestFullRefresh_("nextion-home", true);
        }
        if (inputLocked_) {
            LOGI("FCD drops Nextion event while input locked event=%s command=%s",
                 eventTypeName_(event.type),
                 commandName_(event.command));
            ++drained;
            continue;
        }
        const bool queued = enqueueEvent_(event);
        if (queued && event.type == HmiEventType::ConfigEnter) {
            renderCachedConfigView_(event, millis());
        }
        ++drained;
    }
}

void FlowConnectDisplayUdpClientModule::serviceEventTx_()
{
    if (pendingLen_ > 0) return;
    HmiEvent event{};
    if (!peekEvent_(event)) return;
    if (sendEvent_(event)) {
        popEvent_();
    }
}

bool FlowConnectDisplayUdpClientModule::enqueueEvent_(const HmiEvent& event)
{
    const uint8_t next = (uint8_t)((eventHead_ + 1U) % NEXTION_EVENT_QUEUE_SIZE);
    if (next == eventTail_) {
        LOGW("FCD Nextion event queue full drop type=%s command=%s",
             eventTypeName_(event.type),
             commandName_(event.command));
        return false;
    }
    eventQueue_[eventHead_] = event;
    eventHead_ = next;
    return true;
}

bool FlowConnectDisplayUdpClientModule::dequeueEvent_(HmiEvent& out)
{
    out = HmiEvent{};
    if (eventHead_ == eventTail_) return false;
    out = eventQueue_[eventTail_];
    eventTail_ = (uint8_t)((eventTail_ + 1U) % NEXTION_EVENT_QUEUE_SIZE);
    return true;
}

bool FlowConnectDisplayUdpClientModule::peekEvent_(HmiEvent& out) const
{
    out = HmiEvent{};
    if (eventHead_ == eventTail_) return false;
    out = eventQueue_[eventTail_];
    return true;
}

void FlowConnectDisplayUdpClientModule::popEvent_()
{
    if (eventHead_ == eventTail_) return;
    eventTail_ = (uint8_t)((eventTail_ + 1U) % NEXTION_EVENT_QUEUE_SIZE);
}

bool FlowConnectDisplayUdpClientModule::sendEvent_(const HmiEvent& event)
{
    HmiUdpEventPayload payload{};
    hmiUdpEventToPayload(event, payload);
    const bool ok = queueReliablePacket_(HmiUdpMsgType::HmiEvent, &payload, sizeof(payload));
    if (ok) {
        logEvent_("FCD -> flow.io", event);
    } else {
        LOGW("FCD failed to queue event for flow.io event=%s command=%s row=%u pending=%s seq=%u",
             eventTypeName_(event.type),
             commandName_(event.command),
             (unsigned)event.row,
             pendingLen_ > 0U ? msgTypeName_(pendingType_) : "none",
             (unsigned)pendingSeq_);
    }
    return ok;
}

bool FlowConnectDisplayUdpClientModule::queueReliablePacket_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen)
{
    if (pendingLen_ > 0) {
        LOGW("FCD reliable TX busy drop refused type=%s pending=%s seq=%u",
             msgTypeName_(type),
             msgTypeName_(pendingType_),
             (unsigned)pendingSeq_);
        return false;
    }
    pendingSeq_ = txSeq_;
    pendingType_ = type;
    size_t packetLen = 0;
    if (!hmiUdpBuildPacket(pendingBuf_,
                           sizeof(pendingBuf_),
                           packetLen,
                           type,
                           txSeq_++,
                           lastRxSeq_,
                           HMI_UDP_FLAG_ACK_REQUIRED,
                           payload,
                           payloadLen)) {
        pendingSeq_ = 0;
        pendingType_ = HmiUdpMsgType::Error;
        return false;
    }
    LOGI("FCD queued %s seq=%u len=%u",
         msgTypeName_(type),
         (unsigned)pendingSeq_,
         (unsigned)packetLen);
    pendingLen_ = packetLen;
    pendingAttempts_ = 0;
    pendingLastSendMs_ = 0;
    servicePendingAck_(millis());
    return pendingLen_ > 0;
}

bool FlowConnectDisplayUdpClientModule::sendRtcReadResponse_()
{
    HmiRtcDateTime rtc{};
    if (!nextion_.readRtc(rtc, 180U)) {
        LOGW("FCD Nextion RTC read failed");
        return false;
    }

    HmiUdpRtcPayload payload{};
    hmiUdpRtcToPayload(rtc, payload);
    const bool ok = queueReliablePacket_(HmiUdpMsgType::RtcReadResponse, &payload, sizeof(payload));
    LOGD("FCD RTC response queued ok=%d value=%u-%02u-%02u %02u:%02u:%02u",
         ok ? 1 : 0,
         (unsigned)rtc.year,
         (unsigned)rtc.month,
         (unsigned)rtc.day,
         (unsigned)rtc.hour,
         (unsigned)rtc.minute,
         (unsigned)rtc.second);
    return ok;
}

bool FlowConnectDisplayUdpClientModule::handleLocalCommand_(const HmiEvent& event)
{
    if (event.type != HmiEventType::Command) return false;
    if (event.command != HmiCommandId::DisplayWifiFactoryReset) return false;

    LOGW("FCD local Nextion command: WiFi factory reset requested");
    (void)requestWifiFactoryReset_();
    return true;
}

bool FlowConnectDisplayUdpClientModule::requestWifiFactoryReset_()
{
    if (wifiFactoryResetPending_) return true;
    if (!cfgStore_) {
        LOGE("FCD WiFi factory reset failed: ConfigStore unavailable");
        (void)nextion_.publishHomeText(HmiHomeTextField::ErrorMessage, "WiFi reset failed");
        return false;
    }

    const bool patchOk = cfgStore_->applyJson("{\"wifi\":{\"enabled\":true,\"ssid\":\"\",\"pass\":\"\"}}");

    WiFi.mode(WIFI_MODE_STA);
    delay(20);
    (void)WiFi.disconnect(false, true);
    esp_err_t restoreErr = esp_wifi_restore();
    if (restoreErr == ESP_ERR_WIFI_NOT_INIT) {
        WiFi.mode(WIFI_MODE_STA);
        delay(20);
        restoreErr = esp_wifi_restore();
    }
    (void)WiFi.disconnect(true, true);

    if (!patchOk) {
        LOGE("FCD WiFi factory reset failed patch=%d wifi_err=%d",
             patchOk ? 1 : 0,
             (int)restoreErr);
        (void)nextion_.publishHomeText(HmiHomeTextField::ErrorMessage, "WiFi reset failed");
        return false;
    }

    linked_ = false;
    started_ = false;
    pendingLen_ = 0;
    pendingAttempts_ = 0;
    wifiFactoryResetPending_ = true;
    wifiFactoryResetAtMs_ = millis() + 900U;
    (void)nextion_.publishHomeText(HmiHomeTextField::ErrorMessage, "WiFi reset...");
    setFlowConnectionVisible_(false, "wifi-factory-reset", true);
    LOGW("FCD WiFi factory reset done patch=%d wifi_err=%d reboot_ms=900",
         patchOk ? 1 : 0,
         (int)restoreErr);
    return true;
}

void FlowConnectDisplayUdpClientModule::serviceWifiFactoryReset_(uint32_t nowMs)
{
    if (!wifiFactoryResetPending_) return;
    if ((int32_t)(nowMs - wifiFactoryResetAtMs_) < 0) return;
    LOGW("FCD reboot after WiFi factory reset");
    delay(20);
    esp_restart();
}

void FlowConnectDisplayUdpClientModule::requestFullRefresh_(const char* reason, bool force)
{
    if (!linked_) return;
    const uint32_t now = millis();
    if (!force &&
        lastHomeRefreshRequestMs_ != 0U &&
        (uint32_t)(now - lastHomeRefreshRequestMs_) < HomeRefreshThrottleMs) {
        return;
    }
    lastHomeRefreshRequestMs_ = now;
    const bool ok = sendPacket_(HmiUdpMsgType::FullRefresh, nullptr, 0U);
    LOGD("FCD requested flow.io full refresh reason=%s ok=%d",
         reason ? reason : "unknown",
         ok ? 1 : 0);
}

void FlowConnectDisplayUdpClientModule::servicePageProbe_(uint32_t nowMs)
{
    if ((uint32_t)(nowMs - lastPageProbeMs_) >= PageProbePeriodMs) {
        lastPageProbeMs_ = nowMs;
        const bool ok = nextion_.requestPageReport();
        if (!ok) {
            LOGW("FCD Nextion page probe send failed");
        }
    }

    uint8_t page = 0;
    if (nextion_.currentPage(page)) {
        logDisplayState_("page-probe");
        const bool pageChanged = page != lastFlowConnectPage_;
        if (pageChanged) {
            lastFlowConnectPage_ = page;
        }
        if (nextion_.isConfigPage()) {
            configPageActive_ = true;
        } else if (nextion_.isHomePage()) {
            configPageActive_ = false;
            cancelConfigRendering_(nowMs, "home-page-probe");
        }
        if (pageChanged && nextion_.isHomePage()) {
            setFlowConnectionVisible_(linked_, "home-page-probe", true);
            requestFullRefresh_("home-page-probe");
        }
    }
}

void FlowConnectDisplayUdpClientModule::scheduleConfigRender_(uint32_t nowMs, const char* reason)
{
    setInputLocked_(true, reason, nowMs);
    configRenderPending_ = true;
    configRenderDueMs_ = nowMs + ConfigRenderDelayMs;
    LOGD("FCD config render scheduled reason=%s rows=%u",
         reason ? reason : "unknown",
         (unsigned)configView_.rowCountOnPage);
    logDisplayState_("config-render-scheduled", true);
}

void FlowConnectDisplayUdpClientModule::scheduleConfigValuesRefresh_(uint32_t nowMs, const char* reason)
{
    if (!configValuesPending_) configValuesStartedMs_ = nowMs;
    configValuesPending_ = true;
    configValuesDueMs_ = nowMs + ConfigValuesDelayMs;
    LOGD("FCD config values refresh scheduled reason=%s",
         reason ? reason : "unknown");
}

void FlowConnectDisplayUdpClientModule::resetConfigView_()
{
    configView_ = ConfigMenuView{};
}

void FlowConnectDisplayUdpClientModule::renderCachedConfigView_(const HmiEvent& event, uint32_t nowMs)
{
    if (!configViewCacheValid_ ||
        configViewCachePageId_ != event.pageId ||
        nextion_.isSleeping()) {
        LOGD("FCD no matching cached menu for ConfigEnter pageId=%u valid=%u cachedPage=%u",
             (unsigned)event.pageId,
             configViewCacheValid_ ? 1U : 0U,
             (unsigned)configViewCachePageId_);
        return;
    }

    setInputLocked_(true, "config-enter-cache", nowMs);
    const bool rendered = nextion_.renderConfigMenu(configView_);
    const bool loadingHidden = rendered && nextion_.setObjectVisible("tLoading", false);
    if (!rendered) {
        setInputLocked_(false, "config-enter-cache-failed", millis());
    }
    LOGI("FCD cached menu render pageId=%u page=%u/%u rows=%u ok=%u loadingHidden=%u bytes=%u",
         (unsigned)event.pageId,
         (unsigned)(configView_.pageIndex + 1U),
         (unsigned)configView_.pageCount,
         (unsigned)configView_.rowCountOnPage,
         rendered ? 1U : 0U,
         loadingHidden ? 1U : 0U,
         (unsigned)sizeof(configView_));
}

void FlowConnectDisplayUdpClientModule::cancelConfigRendering_(uint32_t nowMs, const char* reason)
{
    configBatchActive_ = false;
    configRenderPending_ = false;
    configValuesPending_ = false;
    setInputLocked_(false, reason, nowMs);
}

void FlowConnectDisplayUdpClientModule::serviceConfigRendering_(uint32_t nowMs)
{
    if (!linked_ || nextion_.isSleeping() || !configPageActive_) return;
    if (configRenderPending_ && (int32_t)(nowMs - configRenderDueMs_) >= 0) {
        // The driver can be temporarily unavailable (page transition or
        // minimum render interval). Retain the latest view until it renders
        // or the existing touch-lock watchdog expires.
        if ((uint32_t)(nowMs - inputLockedAtMs_) >= InputLockMaxMs) return;
        if (!nextion_.isConfigPage() || !nextion_.renderConfigMenu(configView_)) {
            configRenderDueMs_ = nowMs + ConfigRenderRetryMs;
            LOGD("FCD config render deferred; retry scheduled");
            return;
        }
        configRenderPending_ = false;
        // The full render included any value updates accumulated meanwhile.
        configValuesPending_ = false;
        const bool loadingHidden = nextion_.setObjectVisible("tLoading", false);
        LOGD("FCD config render complete page=%u rows=%u loadingHidden=%u",
             (unsigned)(configView_.pageIndex + 1U),
             (unsigned)configView_.rowCountOnPage,
             loadingHidden ? 1U : 0U);
        logDisplayState_("config-render-complete");
        setInputLocked_(false, "config-render-complete", nowMs);
    }

    if (!configBatchActive_ && !configRenderPending_ && configValuesPending_ &&
        (int32_t)(nowMs - configValuesDueMs_) >= 0) {
        if ((uint32_t)(nowMs - configValuesStartedMs_) >= InputLockMaxMs) {
            configValuesPending_ = false;
            LOGW("FCD config values refresh retry deadline expired");
        } else if (nextion_.isConfigPage() && nextion_.refreshConfigMenuValues(configView_)) {
            configValuesPending_ = false;
            LOGD("FCD config values refresh complete");
        } else {
            configValuesDueMs_ = nowMs + ConfigRenderRetryMs;
        }
    }
}

void FlowConnectDisplayUdpClientModule::setInputLocked_(bool locked, const char* reason, uint32_t nowMs)
{
    if (inputLocked_ == locked) return;
    inputLocked_ = locked;
    if (locked) {
        inputLockedAtMs_ = nowMs;
    }
    const bool ok = nextion_.setTouchEnabled(!locked);
    LOGD("FCD Nextion touch %s reason=%s ok=%d",
         locked ? "locked" : "unlocked",
         reason ? reason : "unknown",
         ok ? 1 : 0);
    logDisplayState_(reason ? reason : "touch-lock", true);
}

void FlowConnectDisplayUdpClientModule::logDisplayState_(const char* reason, bool force)
{
    uint8_t nextionPage = 0xFFU;
    bool pageKnown = nextion_.currentPage(nextionPage);
    uint8_t logicalPage = 0xFFU;
    if (pageKnown) {
        if (nextion_.isHomePage()) {
            logicalPage = 0U;
        } else if (nextion_.isConfigPage()) {
            logicalPage = 1U;
        }
    }

    const uint8_t configPage = (uint8_t)(configView_.pageIndex + 1U);
    const bool changed =
        force ||
        nextionPage != lastLoggedNextionPage_ ||
        logicalPage != lastLoggedLogicalPage_ ||
        configPage != lastLoggedConfigPage_ ||
        configView_.pageCount != lastLoggedConfigPageCount_ ||
        configView_.rowCountOnPage != lastLoggedConfigRows_ ||
        configView_.mode != lastLoggedConfigMode_ ||
        strncmp(configView_.breadcrumb, lastLoggedConfigPath_, sizeof(lastLoggedConfigPath_)) != 0;
    if (!changed) return;

    lastLoggedNextionPage_ = nextionPage;
    lastLoggedLogicalPage_ = logicalPage;
    lastLoggedConfigPage_ = configPage;
    lastLoggedConfigPageCount_ = configView_.pageCount;
    lastLoggedConfigRows_ = configView_.rowCountOnPage;
    lastLoggedConfigMode_ = configView_.mode;
    copyText_(lastLoggedConfigPath_, sizeof(lastLoggedConfigPath_), configView_.breadcrumb);

    LOGD("FCD state reason=%s nextionPage=%s%u logicalPage=%u(%s) configPage=%u/%u mode=%s rows=%u submenu='%s' inputLocked=%u batch=%u renderPending=%u valuesPending=%u",
         reason ? reason : "state",
         pageKnown ? "" : "?",
         (unsigned)nextionPage,
         (unsigned)logicalPage,
         logicalPage == 0U ? "Home" : (logicalPage == 1U ? "Config" : "Other"),
         (unsigned)configPage,
         (unsigned)configView_.pageCount,
         menuModeName_(configView_.mode),
         (unsigned)configView_.rowCountOnPage,
         configView_.breadcrumb,
         inputLocked_ ? 1U : 0U,
         configBatchActive_ ? 1U : 0U,
         configRenderPending_ ? 1U : 0U,
         configValuesPending_ ? 1U : 0U);
}

void FlowConnectDisplayUdpClientModule::logEvent_(const char* prefix, const HmiEvent& event) const
{
    if (isMenuEvent_(event.type)) {
        LOGI("%s event=%s command=%s ctxRef=%lu row=%u value=%u dir=%d slider=%.2f text='%s'",
             prefix ? prefix : "HMI",
             eventTypeName_(event.type),
             commandName_(event.command),
             (unsigned long)event.contextRef,
             (unsigned)event.row,
             (unsigned)event.value,
             (int)event.direction,
             (double)event.sliderValue,
             event.text);
        return;
    }
    if (event.type == HmiEventType::Command) {
        LOGI("%s command=%s value=%u",
             prefix ? prefix : "HMI", commandName_(event.command), (unsigned)event.value);
        return;
    }
    LOGD("%s event=%s command=%s ctxRef=%lu row=%u value=%u dir=%d slider=%.2f text='%s'",
         prefix ? prefix : "HMI",
         eventTypeName_(event.type),
         commandName_(event.command),
         (unsigned long)event.contextRef,
         (unsigned)event.row,
         (unsigned)event.value,
         (int)event.direction,
         (double)event.sliderValue,
         event.text);
}

bool FlowConnectDisplayUdpClientModule::isMenuEvent_(HmiEventType type)
{
    return type == HmiEventType::Back ||
           type == HmiEventType::Validate ||
           type == HmiEventType::NextPage ||
           type == HmiEventType::PrevPage ||
           type == HmiEventType::RowActivate ||
           type == HmiEventType::RowToggle ||
           type == HmiEventType::RowCycle ||
           type == HmiEventType::RowSetText ||
           type == HmiEventType::RowSetSlider ||
           type == HmiEventType::RowEdit ||
           type == HmiEventType::ConfigEnter ||
           type == HmiEventType::ConfigExit;
}

void FlowConnectDisplayUdpClientModule::servicePendingAck_(uint32_t nowMs)
{
    if (pendingLen_ == 0 || !linked_) return;
    uint32_t retryDelayMs = AckRetryMs;
    if (pendingAttempts_ > 1U) {
        const uint8_t backoffShift = pendingAttempts_ >= 5U ? 4U : (uint8_t)(pendingAttempts_ - 1U);
        retryDelayMs <<= backoffShift;
        if (retryDelayMs > AckRetryMaxMs) retryDelayMs = AckRetryMaxMs;
    }
    if (pendingAttempts_ > 0U && (uint32_t)(nowMs - pendingLastSendMs_) < retryDelayMs) return;
    if (!udp_.beginPacket(flowIp_, flowPort_)) return;
    const size_t written = udp_.write(pendingBuf_, pendingLen_);
    const int endResult = udp_.endPacket();
    if (written == pendingLen_ && endResult == 1) {
        if (pendingAttempts_ < UINT8_MAX) ++pendingAttempts_;
        pendingLastSendMs_ = nowMs;
        LOGI("FCD sent %s seq=%u attempt=%u len=%u",
             msgTypeName_(pendingType_),
             (unsigned)pendingSeq_,
             (unsigned)pendingAttempts_,
             (unsigned)pendingLen_);
    }
}

void FlowConnectDisplayUdpClientModule::markSeen_(uint32_t nowMs)
{
    lastSeenMs_ = nowMs;
}

void FlowConnectDisplayUdpClientModule::setFlowConnectionVisible_(bool visible, const char* reason, bool force)
{
    const HmiDisplayIdentity identity = nextion_.hasDisplayIdentity()
        ? nextion_.displayIdentity() : cachedDisplayIdentity_;
    visible = NextionPagePolicy::showConnectionIndicator(visible, identity);
    if (!force && flowConnectVisible_ == visible) return;
    const bool ok = nextion_.setObjectVisible(FlowConnectionStateObject, visible);
    if (ok) flowConnectVisible_ = visible;
    LOGD("FCD flow.io connection indicator visible=%u reason=%s ok=%d",
         visible ? 1U : 0U,
         reason ? reason : "state",
         ok ? 1 : 0);
}

void FlowConnectDisplayUdpClientModule::handleLinkLost_()
{
    linked_ = false;
    // Do not wait for the previous discovery timer, especially in sleep.
    lastHelloMs_ = millis() - HelloPeriodMs;
    discoveryStartedMs_ = millis();
    discoveryWarningLogged_ = false;
    lastFirmwareInfoMs_ = 0U;
    identityReportPending_ = true;
    identityPendingSeq_ = 0U;
    lastIdentityReportMs_ = 0U;
    // Retain the unacknowledged event and queued Nextion actions. Discovery
    // resumes automatically; the same sequence is retried after Welcome so
    // Flow.io can deduplicate it if it had accepted the event before its ACK
    // was lost. Display-bound rendering is reconstructed from a fresh snapshot.
    if (pendingType_ != HmiUdpMsgType::HmiEvent) {
        pendingLen_ = 0U;
        pendingType_ = HmiUdpMsgType::Error;
        pendingAttempts_ = 0U;
        pendingLastSendMs_ = 0U;
    }
    configPageActive_ = false;
    configBatchActive_ = false;
    configRenderPending_ = false;
    configValuesPending_ = false;
    if (!nextion_.isSleeping()) {
        setFlowConnectionVisible_(false, "link-lost");
        setInputLocked_(false, "link-lost", millis());
    } else {
        inputLocked_ = false;
    }
    if (!lostShown_) {
        lostShown_ = true;
        if (!nextion_.isSleeping()) {
            (void)nextion_.publishHomeText(HmiHomeTextField::ErrorMessage, "Connexion flow.io perdue");
        }
        LOGI("FCD lost flow.io link");
    }
}

bool FlowConnectDisplayUdpClientModule::wifiConnected_() const
{
    return wifiSvc_ && wifiSvc_->isConnected && wifiSvc_->isConnected(wifiSvc_->ctx);
}

void FlowConnectDisplayUdpClientModule::copyText_(char* out, size_t outLen, const char* in)
{
    if (!out || outLen == 0) return;
    out[0] = '\0';
    if (!in) return;
    size_t i = 0;
    while (i + 1 < outLen && in[i] != '\0') {
        out[i] = in[i];
        ++i;
    }
    out[i] = '\0';
}

void FlowConnectDisplayUdpClientModule::nextionDebugCallback_(void*, const char* kind, const uint8_t* data, uint8_t len)
{
    if (strcmp(kind ? kind : "", "tx-cmd") == 0) {
        char command[160U]{};
        const size_t copyLen = len < sizeof(command) - 1U ? len : sizeof(command) - 1U;
        memcpy(command, data, copyLen);
        command[copyLen] = '\0';
        LOGD("Nextion UART TX cmd: %s", command);
        return;
    }

    char hex[3U * 64U + 1U]{};
    size_t pos = 0;
    for (uint8_t i = 0; i < len && pos + 3U < sizeof(hex); ++i) {
        const int written = snprintf(hex + pos, sizeof(hex) - pos, "%s%02X", i == 0 ? "" : " ", (unsigned)data[i]);
        if (written <= 0) break;
        pos += (size_t)written;
    }

    if (strcmp(kind ? kind : "", "touch") == 0 && len >= 6U) {
        LOGD("Nextion native touch page=%u component=%u state=%u raw=%s",
             (unsigned)data[0],
             (unsigned)data[1],
             (unsigned)data[2],
             hex);
        return;
    }

    if (strcmp(kind ? kind : "", "page-rx") == 0 && len >= 4U) {
        LOGD("Nextion UART RX page report page=%u raw=%s", (unsigned)data[0], hex);
        return;
    }

    if (strcmp(kind ? kind : "", "custom-rx") == 0) {
        if (len >= 1U && data[0] == 0x60U)
            LOGI("Nextion UART RX home action frame len=%u raw=%s", (unsigned)len, hex);
        else LOGD("Nextion UART RX custom frame len=%u raw=%s", (unsigned)len, hex);
        return;
    }

    LOGW("Nextion UART RX %s len=%u raw=%s",
         kind ? kind : "?",
         (unsigned)len,
         hex);
}

const char* FlowConnectDisplayUdpClientModule::msgTypeName_(HmiUdpMsgType type)
{
    switch (type) {
        case HmiUdpMsgType::Hello: return "Hello";
        case HmiUdpMsgType::DisplayIdentity: return "DisplayIdentity";
        case HmiUdpMsgType::Welcome: return "Welcome";
        case HmiUdpMsgType::Ping: return "Ping";
        case HmiUdpMsgType::Pong: return "Pong";
        case HmiUdpMsgType::Ack: return "Ack";
        case HmiUdpMsgType::HomeText: return "HomeText";
        case HmiUdpMsgType::HomeGauge: return "HomeGauge";
        case HmiUdpMsgType::HomeStateBits: return "HomeStateBits";
        case HmiUdpMsgType::SleepTimeout: return "SleepTimeout";
        case HmiUdpMsgType::HomeAlarmBits: return "HomeAlarmBits";
        case HmiUdpMsgType::FullRefresh: return "FullRefresh";
        case HmiUdpMsgType::HomeV2Needles: return "HomeV2Needles";
        case HmiUdpMsgType::HmiEvent: return "HmiEvent";
        case HmiUdpMsgType::ConfigStart: return "ConfigStart";
        case HmiUdpMsgType::ConfigRow: return "ConfigRow";
        case HmiUdpMsgType::ConfigEnd: return "ConfigEnd";
        case HmiUdpMsgType::ConfigValues: return "ConfigValues";
        case HmiUdpMsgType::ConfigViewSnapshot: return "ConfigViewSnapshot";
        case HmiUdpMsgType::RtcReadRequest: return "RtcReadRequest";
        case HmiUdpMsgType::RtcReadResponse: return "RtcReadResponse";
        case HmiUdpMsgType::RtcWrite: return "RtcWrite";
        case HmiUdpMsgType::Error: return "Error";
        default: return "?";
    }
}

const char* FlowConnectDisplayUdpClientModule::eventTypeName_(HmiEventType type)
{
    switch (type) {
        case HmiEventType::None: return "None";
        case HmiEventType::Home: return "Home";
        case HmiEventType::Back: return "Back";
        case HmiEventType::Validate: return "Validate";
        case HmiEventType::NextPage: return "NextPage";
        case HmiEventType::PrevPage: return "PrevPage";
        case HmiEventType::RowActivate: return "RowActivate";
        case HmiEventType::RowToggle: return "RowToggle";
        case HmiEventType::RowCycle: return "RowCycle";
        case HmiEventType::RowSetText: return "RowSetText";
        case HmiEventType::RowSetSlider: return "RowSetSlider";
        case HmiEventType::RowEdit: return "RowEdit";
        case HmiEventType::Command: return "Command";
        case HmiEventType::Page: return "Page";
        case HmiEventType::ConfigEnter: return "ConfigEnter";
        case HmiEventType::ConfigExit: return "ConfigExit";
        case HmiEventType::DisplaySleep: return "DisplaySleep";
        case HmiEventType::DisplayWake: return "DisplayWake";
        default: return "?";
    }
}

const char* FlowConnectDisplayUdpClientModule::commandName_(HmiCommandId command)
{
    switch (command) {
        case HmiCommandId::None: return "None";
        case HmiCommandId::HomeFiltrationSet: return "HomeFiltrationSet";
        case HmiCommandId::HomeOperatingModeSet: return "HomeOperatingModeSet";
        case HmiCommandId::HomeSyncRequest: return "HomeSyncRequest";
        case HmiCommandId::HomeFiltrationToggle: return "HomeFiltrationToggle";
        case HmiCommandId::HomeOperatingModeCycle: return "HomeOperatingModeCycle";
        case HmiCommandId::HomeWinterModeSelect: return "HomeWinterModeSelect";
        case HmiCommandId::HomeLightsToggle: return "HomeLightsToggle";
        case HmiCommandId::HomeRobotToggle: return "HomeRobotToggle";
        case HmiCommandId::HomeConfigOpen: return "HomeConfigOpen";
        case HmiCommandId::HomePhPumpSet: return "HomePhPumpSet";
        case HmiCommandId::HomeOrpPumpSet: return "HomeOrpPumpSet";
        case HmiCommandId::HomePhPumpToggle: return "HomePhPumpToggle";
        case HmiCommandId::HomeOrpPumpToggle: return "HomeOrpPumpToggle";
        case HmiCommandId::DisplayWifiFactoryReset: return "DisplayWifiFactoryReset";
        case HmiCommandId::HomeHeaterToggle: return "HomeHeaterToggle";
        case HmiCommandId::HomeFillingToggle: return "HomeFillingToggle";
        case HmiCommandId::HomeAnimCapabilities: return "HomeAnimCapabilities";
        default: return "?";
    }
}

const char* FlowConnectDisplayUdpClientModule::menuModeName_(ConfigMenuMode mode)
{
    switch (mode) {
        case ConfigMenuMode::Browse: return "Browse";
        case ConfigMenuMode::Edit: return "Edit";
        default: return "?";
    }
}

const char* FlowConnectDisplayUdpClientModule::widgetName_(ConfigMenuWidget widget)
{
    switch (widget) {
        case ConfigMenuWidget::Text: return "Text";
        case ConfigMenuWidget::Switch: return "Switch";
        case ConfigMenuWidget::Select: return "Select";
        case ConfigMenuWidget::Slider: return "Slider";
        default: return "?";
    }
}
