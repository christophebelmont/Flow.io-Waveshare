/**
 * @file WifiProvisioningModule.cpp
 * @brief WiFi provisioning overlay implementation.
 */

#include "WifiProvisioningModule.h"

#include "App/BuildFlags.h"
#include "Core/FirmwareVersion.h"
#include "Modules/HMIModule/Drivers/NextionDisplayIdentity.h"
#include "../../../../../shared/hmi/NextionTftRecovery.h"
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
#include "Core/Generated/ProvisioningPortalAssets_Generated.h"
#endif

#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::WifiProvisioningModule)
#include "Core/ModuleLog.h"

#include <ArduinoJson.h>
#include <Update.h>
#include <HTTPClient.h>
#include <mbedtls/sha256.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_wifi.h>

#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {
constexpr const char* kDefaultApPass = "flowio1234";
WifiProvisioningModule* gWifiProvisioningInstance = nullptr;
constexpr wifi_auth_mode_t kProvisioningApAuthMode = WIFI_AUTH_WPA2_PSK;
constexpr wifi_cipher_type_t kProvisioningApCipher = WIFI_CIPHER_TYPE_CCMP;
constexpr uint8_t kProvisioningApChannel = 1U;
constexpr uint8_t kProvisioningApMaxConnections = 2U;

#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
struct WebLogModuleOption {
    LogModuleId id;
    const char* name;
};

constexpr WebLogModuleOption kWebLogModules[] = {
    {(LogModuleId)LogModuleIdValue::FlowConnectDisplayUdpClientModule, "Remote Display / Nextion"},
    {(LogModuleId)LogModuleIdValue::WifiModule, "WiFi"},
    {(LogModuleId)LogModuleIdValue::WifiProvisioningModule, "Portail Web"},
    {(LogModuleId)LogModuleIdValue::LogHub, "LogHub"},
    {(LogModuleId)LogModuleIdValue::LogDispatcher, "Distribution des logs"},
    {(LogModuleId)LogModuleIdValue::EventBusModule, "Bus d’événements"},
    {(LogModuleId)LogModuleIdValue::ConfigStoreModule, "Configuration"},
    {(LogModuleId)LogModuleIdValue::DataStoreModule, "Données"}
};

const char* logLevelName_(LogLevel level)
{
    switch (level) {
        case LogLevel::Debug: return "debug";
        case LogLevel::Info: return "info";
        case LogLevel::Warn: return "warn";
        case LogLevel::Error: return "error";
    }
    return "info";
}
#endif

const char* wifiModeName_(wifi_mode_t mode)
{
    switch (mode) {
    case WIFI_MODE_NULL: return "NULL";
    case WIFI_MODE_STA: return "STA";
    case WIFI_MODE_AP: return "AP";
    case WIFI_MODE_APSTA: return "APSTA";
    default: return "?";
    }
}

const char* wifiAuthName_(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN: return "OPEN";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA_PSK";
    case WIFI_AUTH_WPA2_PSK: return "WPA2_PSK";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA_WPA2_PSK";
#if defined(WIFI_AUTH_WPA2_ENTERPRISE)
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2_ENTERPRISE";
#endif
#if defined(WIFI_AUTH_WPA3_PSK)
    case WIFI_AUTH_WPA3_PSK: return "WPA3_PSK";
#endif
#if defined(WIFI_AUTH_WPA2_WPA3_PSK)
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2_WPA3_PSK";
#endif
#if defined(WIFI_AUTH_WAPI_PSK)
    case WIFI_AUTH_WAPI_PSK: return "WAPI_PSK";
#endif
    default: return "?";
    }
}

const char* wifiCipherName_(wifi_cipher_type_t cipher)
{
    switch (cipher) {
    case WIFI_CIPHER_TYPE_NONE: return "NONE";
    case WIFI_CIPHER_TYPE_WEP40: return "WEP40";
    case WIFI_CIPHER_TYPE_WEP104: return "WEP104";
    case WIFI_CIPHER_TYPE_TKIP: return "TKIP";
    case WIFI_CIPHER_TYPE_CCMP: return "CCMP";
#if defined(WIFI_CIPHER_TYPE_TKIP_CCMP)
    case WIFI_CIPHER_TYPE_TKIP_CCMP: return "TKIP_CCMP";
#endif
#if defined(WIFI_CIPHER_TYPE_AES_CMAC128)
    case WIFI_CIPHER_TYPE_AES_CMAC128: return "AES_CMAC128";
#endif
    default: return "?";
    }
}
}

void WifiProvisioningModule::init(ConfigStore& cfg, ServiceRegistry& services)
{
    cfgStore_ = &cfg;
    services_ = &services;
    wifiSvc_ = services.get<WifiService>(ServiceId::Wifi);
    hmiSvc_ = services.get<HmiService>(ServiceId::Hmi);
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
    logHubSvc_ = services.get<LogHubService>(ServiceId::LogHub);
    webLogSession_ = esp_random();
    const LogSinkRegistryService* sinks = services.get<LogSinkRegistryService>(ServiceId::LogSinks);
    webLogSinkRegistered_ = sinks && sinks->add &&
        sinks->add(sinks->ctx, {&WifiProvisioningModule::captureWebLog_, this});
#endif
    const EventBusService* eventBusSvc = services.get<EventBusService>(ServiceId::EventBus);
    eventBus_ = eventBusSvc ? eventBusSvc->bus : nullptr;
    if (eventBus_) {
        eventBus_->subscribe(EventId::NetworkShutdownPending, &WifiProvisioningModule::onEventStatic_, this);
    }
    bootMs_ = millis();
    networkManager_.begin(bootMs_);
    lastCfgPollMs_ = 0;
    buildApCredentials_();

    gWifiProvisioningInstance = this;
    if (wifiEventHandlerId_ != 0U) {
        WiFi.removeEvent(wifiEventHandlerId_);
        wifiEventHandlerId_ = 0U;
    }
    wifiEventHandlerId_ = WiFi.onEvent(WifiProvisioningModule::onWifiEventSys_);

    LOGI("[NET] Provisioning overlay initialized (eth_timeout=%lu ms, wifi_timeout=%lu ms, AP SSID=%s)",
         (unsigned long)ETH_TIMEOUT_MS,
         (unsigned long)WIFI_TIMEOUT_MS,
         apSsid_);
}

void WifiProvisioningModule::onConfigLoaded(ConfigStore&, ServiceRegistry& services)
{
    services_ = &services;
    hmiSvc_ = services.get<HmiService>(ServiceId::Hmi);
    refreshWifiConfig_();
    observedNetAccessSvc_ = services.get<NetworkAccessService>(ServiceId::NetworkAccess);
    if (!ethernetEnabled_ && !services.has(ServiceId::NetworkAccess)) {
        if (!services.add(ServiceId::NetworkAccess, &netAccessSvc_)) {
            LOGE("service registration failed: %s", toString(ServiceId::NetworkAccess));
        }
        observedNetAccessSvc_ = services.get<NetworkAccessService>(ServiceId::NetworkAccess);
    }
    syncNetworkManagerState_();
    LOGI("[NET] Provisioning config loaded: ethernet=%d wifi_enabled=%d wifi_configured=%d ssid_len=%u pass_len=%u eth_timeout_ms=%lu wifi_timeout_ms=%lu",
         (int)ethernetEnabled_,
         (int)wifiEnabled_,
         (int)wifiConfigured_,
         (unsigned)wifiSsidLen_,
         (unsigned)wifiPassLen_,
         (unsigned long)ETH_TIMEOUT_MS,
         (unsigned long)WIFI_TIMEOUT_MS);
#if !defined(FLOW_PROFILE_MICRONOVA)
    ensurePortalStarted_();
#endif
}

void WifiProvisioningModule::onStart(ConfigStore&, ServiceRegistry&)
{
#if defined(FLOW_PROFILE_MICRONOVA)
    ensurePortalStarted_();
#endif
}

void WifiProvisioningModule::loop()
{
    uint32_t now = millis();
    if (apStartDuringStartEventPending_) {
        apStartDuringStartEventPending_ = false;
        LOGD("Provisioning AP start event during setup mode=%s", wifiModeName_(WiFi.getMode()));
    }
    if (apStopDuringStartEventPending_) {
        apStopDuringStartEventPending_ = false;
        LOGD("Provisioning AP stop event during setup mode=%s", wifiModeName_(WiFi.getMode()));
    }
    if (apProbeEventCount_ != 0U) {
        const uint32_t probeCount = apProbeEventCount_;
        const int probeRssi = apProbeLastRssi_;
        apProbeEventCount_ = 0;
        apProbeCount_ += probeCount;
        if ((now - lastApProbeLogMs_) >= 2000U) {
            lastApProbeLogMs_ = now;
            LOGI("AP probe activity probes=%lu clients=%u rssi=%d",
                 (unsigned long)apProbeCount_,
                 (unsigned)WiFi.softAPgetStationNum(),
                 probeRssi);
        }
    }
    if (apClientConnectedEventPending_) {
        apClientConnectedEventPending_ = false;
        LOGI("AP client connected count=%u", (unsigned)WiFi.softAPgetStationNum());
    }
    if (apClientDisconnectedEventPending_) {
        const uint8_t reason = apClientDisconnectReason_;
        apClientDisconnectedEventPending_ = false;
        const char* reasonName = WiFi.disconnectReasonName((wifi_err_reason_t)reason);
        LOGW("AP client disconnected reason=%u(%s) count=%u",
             (unsigned)reason,
             reasonName ? reasonName : "?",
             (unsigned)WiFi.softAPgetStationNum());
    }
    if (apClientRefreshPending_) {
        apClientRefreshPending_ = false;
        refreshApClientState_(now, true);
    }
    if (apStopEventPending_) {
        apStopEventPending_ = false;
        if (shutdownPending_) {
            LOGI("Provisioning AP stop observed during shutdown; restart suppressed");
        } else if (apActive_) {
            LOGE("Provisioning AP stopped unexpectedly; scheduling restart mode=%s wl=%d",
                 wifiModeName_(WiFi.getMode()),
                 (int)WiFi.status());
            apRestartPending_ = true;
        }
    }
    if (apRestartPending_) {
        apRestartPending_ = false;
        dns_.stop();
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
        stopLightPortal_();
#endif
        apActive_ = false;
        networkManager_.setCaptivePortalRunning(false);
        setHmiCaptivePortalCondition_(false);
        portalLatched_ = false;
        apClientCount_ = 0;
        nextApStartAttemptMs_ = millis() + kApStartRetryMs;
    }
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
    if (portalRebootPending_ && (int32_t)(now - portalRebootAtMs_) >= 0) {
        LOGI("Provisioning reboot now");
        delay(20);
        esp_restart();
    }
#endif
    if (configDirty_ || (now - lastCfgPollMs_) >= kConfigPollMs) {
        lastCfgPollMs_ = now;
        configDirty_ = false;
        refreshWifiConfig_();
    }
    syncNetworkManagerState_();
    const bool forceHmiPortalSync = apActive_ &&
        ((uint32_t)(now - lastHmiCaptivePortalSyncMs_) >= kHmiPortalResyncMs);
    setHmiCaptivePortalCondition_(apActive_, forceHmiPortalSync);

    if (hasStationNetwork_()) {
        if (apActive_) {
            stopCaptivePortal_(networkManager_.hasEthernetIP()
                                   ? "Ethernet is available"
                                   : "STA connected");
        }
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
        // The embedded setup interface is also the minimal system configuration
        // page in normal station mode. Keep its HTTP service available after
        // provisioning, without running captive DNS outside the provisioning AP.
        startLightPortal_();
        handleLightPortalClient_();
#endif
        networkManager_.setNormalServicesStarted(true);
        portalLatched_ = false;
        vTaskDelay(pdMS_TO_TICKS(250));
        return;
    }

    ensurePortalStarted_();

    if (apActive_) {
        // Refresh timestamp after potential AP start delays to avoid stale-now
        // wraparound in probe interval checks.
        now = millis();
        handleStaProbePolicy_(now);
        dns_.processNextRequest();
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
        handleLightPortalClient_();
#endif
    }

    vTaskDelay(pdMS_TO_TICKS(20));
}

void WifiProvisioningModule::ensurePortalStarted_()
{
    if (apActive_ || portalLatched_) return;
    syncNetworkManagerState_();
    if (networkManager_.hasNetwork()) return;

    const NetworkPortalReason reason = evaluatePortalReason_();
    if (reason == NetworkPortalReason::None) return;

    if (startCaptivePortal_(reason)) {
        portalLatched_ = true;
    }
}

bool WifiProvisioningModule::isWebReachable_() const
{
    return isStaConnected_() || apActive_;
}

NetworkAccessMode WifiProvisioningModule::mode_() const
{
    if (isStaConnected_()) return NetworkAccessMode::Station;
    if (apActive_) return NetworkAccessMode::AccessPoint;
    return NetworkAccessMode::None;
}

bool WifiProvisioningModule::getIP_(char* out, size_t len) const
{
    if (!out || len == 0) return false;
    if (isStaConnected_()) {
        return getStaIp_(out, len);
    }
    if (apActive_) {
        return getApIp_(out, len);
    }
    out[0] = '\0';
    return false;
}

bool WifiProvisioningModule::notifyWifiConfigChanged_()
{
    if (shutdownPending_) return true;
    configDirty_ = true;
    if (wifiSvc_ && wifiSvc_->setStaRetryEnabled) {
        (void)wifiSvc_->setStaRetryEnabled(wifiSvc_->ctx, true);
    }
    if (wifiSvc_ && wifiSvc_->requestReconnect) {
        wifiSvc_->requestReconnect(wifiSvc_->ctx);
    }
    return true;
}

bool WifiProvisioningModule::notifyShutdownPending_()
{
    shutdownPending_ = true;
    apRestartPending_ = false;
    apStopEventPending_ = false;
    portalLatched_ = false;
    if (apActive_) {
        LOGI("Provisioning shutdown pending; AP restart disabled");
    }
    return true;
}

void WifiProvisioningModule::onEventStatic_(const Event& e, void* user)
{
    WifiProvisioningModule* self = static_cast<WifiProvisioningModule*>(user);
    if (self) self->onEvent_(e);
}

void WifiProvisioningModule::onEvent_(const Event& e)
{
    if (e.id != EventId::NetworkShutdownPending) return;
    (void)notifyShutdownPending_();
}

void WifiProvisioningModule::buildApCredentials_()
{
    const uint64_t chipId = ESP.getEfuseMac();
    //const uint8_t b0 = (uint8_t)(chipId >> 16);
    //const uint8_t b1 = (uint8_t)(chipId >> 8);
    //const uint8_t b2 = (uint8_t)(chipId >> 0);
    //snprintf(apSsid_, sizeof(apSsid_), "flow.io-%02X%02X%02X", b0, b1, b2);
    uint64_t id=0;
    for(int i=0; i<17; i=i+8) id |= ((chipId >> (40 - i)) & 0xff) << i;
    snprintf(apSsid_, sizeof(apSsid_), "flow.io-%06X", id);
    snprintf(apPass_, sizeof(apPass_), "%s", kDefaultApPass);
}

void WifiProvisioningModule::refreshWifiConfig_()
{
    if (!cfgStore_) return;

    ethernetEnabled_ = false;
    char ethernetJson[96] = {0};
    if (cfgStore_->toJsonModule("ethernet", ethernetJson, sizeof(ethernetJson), nullptr)) {
        StaticJsonDocument<96> ethDoc;
        if (deserializeJson(ethDoc, ethernetJson) == DeserializationError::Ok && ethDoc.is<JsonObjectConst>()) {
            JsonObjectConst ethRoot = ethDoc.as<JsonObjectConst>();
            ethernetEnabled_ = ethRoot["enabled"] | false;
        }
    }

    if (ethernetEnabled_) {
#if defined(FLOW_PROFILE_WAVESHARE)
        fastPortalStart_ = false;
#endif
    }

    char wifiJson[320] = {0};
    if (!cfgStore_->toJsonModule("wifi", wifiJson, sizeof(wifiJson), nullptr)) {
        wifiConfigured_ = false;
        wifiEnabled_ = true;
        wifiSsidLen_ = 0;
        wifiPassLen_ = 0;
#if defined(FLOW_PROFILE_WAVESHARE)
        fastPortalStart_ = !ethernetEnabled_;
#endif
        networkManager_.updateConfig(ethernetEnabled_, wifiEnabled_, wifiConfigured_);
        return;
    }

    StaticJsonDocument<320> doc;
    const DeserializationError err = deserializeJson(doc, wifiJson);
    if (err || !doc.is<JsonObjectConst>()) {
        LOGW("Cannot parse wifi config for provisioning");
        wifiConfigured_ = false;
        wifiEnabled_ = true;
        wifiSsidLen_ = 0;
        wifiPassLen_ = 0;
#if defined(FLOW_PROFILE_WAVESHARE)
        fastPortalStart_ = !ethernetEnabled_;
#endif
        networkManager_.updateConfig(ethernetEnabled_, wifiEnabled_, wifiConfigured_);
        return;
    }

    JsonObjectConst root = doc.as<JsonObjectConst>();
    const char* ssid = root["ssid"] | "";
    const char* pass = root["pass"] | "";
    wifiEnabled_ = root["enabled"] | true;
    wifiSsidLen_ = (uint8_t)strnlen(ssid ? ssid : "", 32U);
    wifiPassLen_ = (uint8_t)strnlen(pass ? pass : "", 64U);
    wifiConfigured_ = wifiEnabled_ && ssid && ssid[0] != '\0';
#if defined(FLOW_PROFILE_WAVESHARE)
    fastPortalStart_ = !ethernetEnabled_ && wifiEnabled_ && !wifiConfigured_;
#endif
    networkManager_.updateConfig(ethernetEnabled_, wifiEnabled_, wifiConfigured_);
}

NetworkPortalReason WifiProvisioningModule::evaluatePortalReason_() const
{
    return networkManager_.portalReason(millis());
}

bool WifiProvisioningModule::startCaptivePortal_(NetworkPortalReason reason)
{
    if (apActive_) return true;
    syncNetworkManagerState_();
    if (networkManager_.hasNetwork()) return false;

    const uint32_t now = millis();
    if ((int32_t)(now - nextApStartAttemptMs_) < 0) {
        return false;
    }
    const uint32_t internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const uint32_t internalLargest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    if ((now - lastApStartPrecheckLogMs_) >= kApStartLogIntervalMs) {
        lastApStartPrecheckLogMs_ = now;
        LOGI("Provisioning AP start precheck mode=%s wl=%d internal_free=%lu largest_internal=%lu",
             wifiModeName_(WiFi.getMode()),
             (int)WiFi.status(),
             (unsigned long)internalFree,
             (unsigned long)internalLargest);
    }
    const bool lowHeap = internalLargest < kApStartMinLargestInternalBytes;
    if (lowHeap) {
        ++apStartDeferredCount_;
        const bool forcedAttempt = (apStartDeferredCount_ >= kApStartForceAfterDefers);
        if (!forcedAttempt) {
            nextApStartAttemptMs_ = now + kApStartRetryMs;
        }
        if ((now - lastApStartDeferredLogMs_) >= kApStartLogIntervalMs) {
            lastApStartDeferredLogMs_ = now;
            LOGE("Provisioning AP start deferred: internal heap too low largest=%lu threshold=%lu deferred=%u",
                 (unsigned long)internalLargest,
                 (unsigned long)kApStartMinLargestInternalBytes,
                 (unsigned)apStartDeferredCount_);
        }
        if (!forcedAttempt) {
            return false;
        }
        LOGW("Provisioning AP forcing low-heap start largest=%lu deferred=%u threshold=%lu",
             (unsigned long)internalLargest,
             (unsigned)apStartDeferredCount_,
             (unsigned long)kApStartMinLargestInternalBytes);
    } else {
        apStartDeferredCount_ = 0;
    }

    if (wifiSvc_ && wifiSvc_->setStaRetryEnabled) {
        (void)wifiSvc_->setStaRetryEnabled(wifiSvc_->ctx, false);
    }
    if (wifiSvc_ && wifiSvc_->requestReconnect) {
        (void)wifiSvc_->requestReconnect(wifiSvc_->ctx);
    }
    delay(80);
    (void)WiFi.disconnect(false, false);
    (void)WiFi.scanDelete();

    // Force strict AP mode during provisioning: avoids STA scans/channel moves
    // that can break client association on some phones.
    (void)WiFi.enableSTA(false);
    const uint32_t staStopWaitStartMs = millis();
    while ((WiFi.getMode() & WIFI_MODE_STA) != 0 &&
           (millis() - staStopWaitStartMs) < kStaStopWaitMs) {
        delay(20);
    }
    if ((WiFi.getMode() & WIFI_MODE_STA) != 0) {
        LOGW("Provisioning AP start: STA still enabled after wait mode=%s wl=%d",
             wifiModeName_(WiFi.getMode()),
             (int)WiFi.status());
    }

    // Reset WiFi mode cleanly before softAP start, then expose the AP only
    // after Arduino/IDF have finished their setup events.
    const wifi_mode_t modeBefore = WiFi.getMode();
    if (modeBefore != WIFI_MODE_NULL) {
        const bool nullOk = WiFi.mode(WIFI_MODE_NULL);
        if (!nullOk) {
            LOGW("Provisioning AP reset to NULL failed current=%s", wifiModeName_(WiFi.getMode()));
        }
        delay(kModeResetSettleMs);
    }
    apStarting_ = true;
    const bool ok = WiFi.softAP(apSsid_,
                                apPass_,
                                kProvisioningApChannel,
                                0,
                                kProvisioningApMaxConnections,
                                false,
                                kProvisioningApAuthMode,
                                kProvisioningApCipher);
    if (!ok) {
        apStarting_ = false;
        LOGE("Cannot start AP portal");
        nextApStartAttemptMs_ = millis() + kApStartRetryMs;
        return false;
    }

    delay(kApStartStableDelayMs);
    apStarting_ = false;
    const wifi_mode_t modeAfterStart = WiFi.getMode();
    if ((modeAfterStart & WIFI_MODE_AP) == 0) {
        LOGE("Provisioning AP start unstable: AP mode missing after settle mode=%s wl=%d",
             wifiModeName_(modeAfterStart),
             (int)WiFi.status());
        nextApStartAttemptMs_ = millis() + kApStartRetryMs;
        return false;
    }

    wifi_config_t apCfg{};
    const esp_err_t apCfgErr = esp_wifi_get_config(WIFI_IF_AP, &apCfg);
    if (apCfgErr == ESP_OK) {
        char appliedSsid[33] = {0};
        const size_t apSsidLen = (size_t)((apCfg.ap.ssid_len <= 32U) ? apCfg.ap.ssid_len : 32U);
        memcpy(appliedSsid, apCfg.ap.ssid, apSsidLen);
        appliedSsid[apSsidLen] = '\0';
        const size_t appliedPassLen = strnlen((const char*)apCfg.ap.password, sizeof(apCfg.ap.password));
        LOGI("Provisioning AP config applied ssid='%s' ssid_len=%u pass_len=%u auth=%s(%u) cipher=%s(%u) ch=%u hidden=%u max_conn=%u",
             appliedSsid,
             (unsigned)apCfg.ap.ssid_len,
             (unsigned)appliedPassLen,
             wifiAuthName_(apCfg.ap.authmode),
             (unsigned)apCfg.ap.authmode,
             wifiCipherName_((wifi_cipher_type_t)apCfg.ap.pairwise_cipher),
             (unsigned)apCfg.ap.pairwise_cipher,
             (unsigned)apCfg.ap.channel,
             (unsigned)apCfg.ap.ssid_hidden,
             (unsigned)apCfg.ap.max_connection);
    } else {
        LOGE("Provisioning AP config read failed err=%d", (int)apCfgErr);
    }

    const IPAddress apIp = WiFi.softAPIP();
    if (apIp[0] == 0 && apIp[1] == 0 && apIp[2] == 0 && apIp[3] == 0) {
        LOGE("Provisioning AP start unstable: AP IP is 0.0.0.0");
        nextApStartAttemptMs_ = millis() + kApStartRetryMs;
        return false;
    }
    dns_.start(kDnsPort, "*", apIp);
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
    startLightPortal_();
    portalCredentialsSaved_ = false;
#endif
    apActive_ = true;
    networkManager_.setCaptivePortalRunning(true);
    setHmiCaptivePortalCondition_(true);
    staProbeActive_ = false;
    apClientEverSeen_ = false;
    lastStaProbeStartMs_ = millis();
    nextApStartAttemptMs_ = 0;
    apStartDeferredCount_ = 0;
    refreshApClientState_(lastStaProbeStartMs_, false);

    const char* reasonTxt = (reason == NetworkPortalReason::MissingCredentials) ? "missing credentials" : "connect timeout";
    LOGW("[NET] No network available, starting captive portal (%s) SSID=%s pass_len=%u auth=%s cipher=%s channel=%u max_conn=%u IP=%u.%u.%u.%u",
         reasonTxt,
         apSsid_,
         (unsigned)strlen(apPass_),
         wifiAuthName_(kProvisioningApAuthMode),
         wifiCipherName_(kProvisioningApCipher),
         (unsigned)kProvisioningApChannel,
         (unsigned)kProvisioningApMaxConnections,
         apIp[0], apIp[1], apIp[2], apIp[3]);
    return true;
}

void WifiProvisioningModule::stopCaptivePortal_(const char* reason)
{
    if (!apActive_) return;

    stopStaProbe_(reason ? reason : "network available");
    if (wifiSvc_ && wifiSvc_->setStaRetryEnabled) {
        (void)wifiSvc_->setStaRetryEnabled(wifiSvc_->ctx, true);
    }
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
    stopLightPortal_();
#endif
    dns_.stop();
    WiFi.softAPdisconnect(true);
    apActive_ = false;
    apClientCount_ = 0;
    lastApClientSeenMs_ = 0;
    lastApClientPollMs_ = 0;
    networkManager_.setCaptivePortalRunning(false);
    setHmiCaptivePortalCondition_(false);
    LOGI("[NET] Captive portal stopped because %s", reason ? reason : "network is available");
}

void WifiProvisioningModule::onWifiEventSys_(arduino_event_t* event)
{
    if (!event) return;
    WifiProvisioningModule* self = gWifiProvisioningInstance;
    if (!self) return;
    self->onWifiEvent_(event);
}

void WifiProvisioningModule::onWifiEvent_(arduino_event_t* event)
{
    if (!event) return;
    switch (event->event_id) {
    case ARDUINO_EVENT_WIFI_AP_START:
        if (apStarting_) {
            apStartDuringStartEventPending_ = true;
        }
        break;
    case ARDUINO_EVENT_WIFI_AP_STOP:
        if (apStarting_) {
            apStopDuringStartEventPending_ = true;
        } else if (apActive_) {
            apStopEventPending_ = true;
        }
        break;
    case ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED: {
        apProbeEventCount_ = apProbeEventCount_ + 1U;
        apProbeLastRssi_ = (int)event->event_info.wifi_ap_probereqrecved.rssi;
        break;
    }
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
        apClientConnectedEventPending_ = true;
        apClientRefreshPending_ = true;
        break;
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED: {
        const uint8_t reason = (uint8_t)event->event_info.wifi_ap_stadisconnected.reason;
        apClientDisconnectReason_ = reason;
        apClientDisconnectedEventPending_ = true;
        apClientRefreshPending_ = true;
        break;
    }
    default:
        break;
    }
}

void WifiProvisioningModule::refreshApClientState_(uint32_t nowMs, bool fromEvent)
{
    if (!apActive_) {
        apClientCount_ = 0;
        return;
    }

    const uint8_t count = WiFi.softAPgetStationNum();
    if (count > 0) {
        lastApClientSeenMs_ = nowMs;
        apClientEverSeen_ = true;
    }
    if (count != apClientCount_) {
        apClientCount_ = count;
        if (fromEvent) {
            LOGI("AP clients changed (event) count=%u", (unsigned)apClientCount_);
        } else {
            LOGI("AP clients changed (poll) count=%u", (unsigned)apClientCount_);
        }
    }
}

void WifiProvisioningModule::startStaProbe_(uint32_t nowMs)
{
    if (staProbeActive_) return;
    if (!wifiEnabled_ || !wifiConfigured_) return;
    if (!apClientEverSeen_) return;

    staProbeActive_ = true;
    lastStaProbeStartMs_ = nowMs;
    if (wifiSvc_ && wifiSvc_->setStaRetryEnabled) {
        (void)wifiSvc_->setStaRetryEnabled(wifiSvc_->ctx, true);
    }
    if (wifiSvc_ && wifiSvc_->requestReconnect) {
        (void)wifiSvc_->requestReconnect(wifiSvc_->ctx);
    }
    LOGI("STA probe started window_ms=%lu ap_clients=%u",
         (unsigned long)kStaProbeWindowMs,
         (unsigned)apClientCount_);
}

void WifiProvisioningModule::stopStaProbe_(const char* reason)
{
    if (!staProbeActive_) return;
    staProbeActive_ = false;

    if (!isStaConnected_()) {
        if (wifiSvc_ && wifiSvc_->setStaRetryEnabled) {
            (void)wifiSvc_->setStaRetryEnabled(wifiSvc_->ctx, false);
        }
        if (wifiSvc_ && wifiSvc_->requestReconnect) {
            (void)wifiSvc_->requestReconnect(wifiSvc_->ctx);
        }
        delay(120);
        if (apActive_ && WiFi.getMode() != WIFI_MODE_AP) {
            LOGI("STA probe forcing AP mode from mode=%s wl=%d",
                 wifiModeName_(WiFi.getMode()),
                 (int)WiFi.status());
            (void)WiFi.mode(WIFI_MODE_AP);
        }
    }

    LOGI("STA probe stopped reason=%s", reason ? reason : "unknown");
}

void WifiProvisioningModule::handleStaProbePolicy_(uint32_t nowMs)
{
    if (!apActive_) return;
    (void)nowMs;
    // Keep provisioning AP in strict AP-only mode until user credentials are
    // updated; do not probe STA in background.
    return;
}

bool WifiProvisioningModule::isStaConnected_() const
{
    if (!wifiSvc_ || !wifiSvc_->isConnected) return false;
    return wifiSvc_->isConnected(wifiSvc_->ctx);
}

bool WifiProvisioningModule::hasStationNetwork_() const
{
    if (isStaConnected_()) return true;
    const NetworkAccessService* net = observedNetAccessSvc_;
    if (!net || !net->mode) return false;
    return net->mode(net->ctx) == NetworkAccessMode::Station;
}

void WifiProvisioningModule::syncNetworkManagerState_()
{
    const bool wifiHasIP = isStaConnected_();
    bool stationNetwork = wifiHasIP;
    if (observedNetAccessSvc_ && observedNetAccessSvc_->mode) {
        stationNetwork = observedNetAccessSvc_->mode(observedNetAccessSvc_->ctx) == NetworkAccessMode::Station;
    }
    const bool ethHasIP = ethernetEnabled_ && stationNetwork && !wifiHasIP;
    networkManager_.updateConfig(ethernetEnabled_, wifiEnabled_, wifiConfigured_);
    networkManager_.updateInterfaces(ethHasIP, wifiHasIP);
    networkManager_.setCaptivePortalRunning(apActive_);
}

void WifiProvisioningModule::setHmiCaptivePortalCondition_(bool active, bool force)
{
    const uint32_t now = millis();
    if (!force &&
        hmiCaptivePortalConditionSynced_ &&
        hmiCaptivePortalActive_ == active) {
        return;
    }
    if (!hmiSvc_ && services_) {
        hmiSvc_ = services_->get<HmiService>(ServiceId::Hmi);
    }
    if (!hmiSvc_) {
        hmiCaptivePortalConditionSynced_ = false;
        return;
    }
    if (hmiSvc_->setLedCondition) {
        (void)hmiSvc_->setLedCondition(hmiSvc_->ctx, HmiLedCondition::CaptivePortalActive, active);
        hmiCaptivePortalConditionSynced_ = true;
        lastHmiCaptivePortalSyncMs_ = now;
    } else {
        hmiCaptivePortalConditionSynced_ = false;
        return;
    }
    hmiCaptivePortalActive_ = active;
}

bool WifiProvisioningModule::getStaIp_(char* out, size_t len) const
{
    if (!out || len == 0) return false;
    if (!wifiSvc_ || !wifiSvc_->getIP) {
        out[0] = '\0';
        return false;
    }
    return wifiSvc_->getIP(wifiSvc_->ctx, out, len);
}

bool WifiProvisioningModule::getApIp_(char* out, size_t len) const
{
    if (!out || len == 0) return false;
    const IPAddress ip = WiFi.softAPIP();
    if (ip[0] == 0 && ip[1] == 0 && ip[2] == 0 && ip[3] == 0) {
        out[0] = '\0';
        return false;
    }
    snprintf(out, len, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    return true;
}

#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
void WifiProvisioningModule::captureWebLog_(void* ctx, const LogEntry& entry)
{
    WifiProvisioningModule* self = static_cast<WifiProvisioningModule*>(ctx);
    if (!self) return;

    const char* module = self->logHubSvc_ && self->logHubSvc_->resolveModuleName
                             ? self->logHubSvc_->resolveModuleName(self->logHubSvc_->ctx, entry.moduleId)
                             : logModuleNameFromId(entry.moduleId);
    const char* level = "?";
    switch (entry.lvl) {
        case LogLevel::Debug: level = "D"; break;
        case LogLevel::Info: level = "I"; break;
        case LogLevel::Warn: level = "W"; break;
        case LogLevel::Error: level = "E"; break;
    }

    char line[WebLogBuffer::LineSize] = {0};
    snprintf(line, sizeof(line), "[%lu ms][%s][%.24s] %.159s",
             (unsigned long)entry.ts_ms,
             level,
             module ? module : "unknown",
             entry.msg);
    portENTER_CRITICAL(&self->webLogsMux_);
    self->webLogs_.append(line);
    portEXIT_CRITICAL(&self->webLogsMux_);
}

void WifiProvisioningModule::sendWebLogs_(WiFiClient& client, const char* query)
{
    uint32_t cursor = 0U;
    uint32_t requestedSession = 0U;
    bool haveSession = false;
    if (query && query[0] != '\0') {
        const char* cursorArg = strstr(query, "cursor=");
        if (cursorArg) {
            cursorArg += 7;
            char* end = nullptr;
            const unsigned long parsed = strtoul(cursorArg, &end, 10);
            if (end == cursorArg || (*end != '\0' && *end != '&') || parsed > UINT32_MAX) {
                sendPlain_(client, "400 Bad Request", "Invalid log cursor");
                return;
            }
            cursor = (uint32_t)parsed;
        }
        const char* sessionArg = strstr(query, "session=");
        if (sessionArg) {
            sessionArg += 8;
            char* end = nullptr;
            const unsigned long parsed = strtoul(sessionArg, &end, 10);
            if (end != sessionArg && (*end == '\0' || *end == '&') && parsed <= UINT32_MAX) {
                requestedSession = (uint32_t)parsed;
                haveSession = true;
            }
        }
    }

    if (!webLogSinkRegistered_) {
        sendPlain_(client, "503 Service Unavailable", "Log capture unavailable");
        return;
    }
    if (!haveSession || requestedSession != webLogSession_) cursor = 0U;

    char output[WebLogBuffer::LineSize * 4U] = {0};
    WebLogBuffer::ReadResult result{};
    portENTER_CRITICAL(&webLogsMux_);
    result = webLogs_.read(cursor, output, sizeof(output));
    portEXIT_CRITICAL(&webLogsMux_);

    char headers[192] = {0};
    const int headerLength = snprintf(headers, sizeof(headers),
        "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n"
        "X-Log-Session: %lu\r\nX-Log-Cursor: %lu\r\nX-Log-Lost: %lu\r\n\r\n",
        (unsigned long)webLogSession_,
        (unsigned long)result.cursor,
        (unsigned long)result.lost);
    if (headerLength > 0 && (size_t)headerLength < sizeof(headers)) {
        client.write((const uint8_t*)headers, (size_t)headerLength);
        client.write((const uint8_t*)output, strlen(output));
    }
}

void WifiProvisioningModule::sendLogLevels_(WiFiClient& client)
{
    if (!logHubSvc_ || !logHubSvc_->getModuleMinLevel) {
        sendJson_(client, "503 Service Unavailable", "{\"ok\":false,\"error\":\"log_levels_unavailable\"}");
        return;
    }

    char response[768] = {0};
    size_t used = (size_t)snprintf(response, sizeof(response), "{\"ok\":true,\"modules\":[");
    for (size_t i = 0; i < sizeof(kWebLogModules) / sizeof(kWebLogModules[0]); ++i) {
        const WebLogModuleOption& option = kWebLogModules[i];
        const LogLevel level = logHubSvc_->getModuleMinLevel(logHubSvc_->ctx, option.id);
        const int wrote = snprintf(response + used,
                                   sizeof(response) - used,
                                   "%s{\"id\":%u,\"name\":\"%s\",\"level\":\"%s\"}",
                                   i == 0U ? "" : ",",
                                   (unsigned)option.id,
                                   option.name,
                                   logLevelName_(level));
        if (wrote < 0 || (size_t)wrote >= sizeof(response) - used) {
            sendJson_(client, "500 Internal Server Error", "{\"ok\":false,\"error\":\"log_levels_overflow\"}");
            return;
        }
        used += (size_t)wrote;
    }
    if (used + 3U >= sizeof(response)) {
        sendJson_(client, "500 Internal Server Error", "{\"ok\":false,\"error\":\"log_levels_overflow\"}");
        return;
    }
    memcpy(response + used, "]}", 3U);
    sendJson_(client, "200 OK", response);
}

void WifiProvisioningModule::setLogLevel_(WiFiClient& client, const char* body)
{
    if (!body || !logHubSvc_ || !logHubSvc_->setModuleMinLevel) {
        sendJson_(client, "503 Service Unavailable", "{\"ok\":false,\"error\":\"log_levels_unavailable\"}");
        return;
    }

    char moduleValue[8] = {0};
    char levelValue[8] = {0};
    if (!getQueryParam_(body, "module", moduleValue, sizeof(moduleValue)) ||
        !getQueryParam_(body, "level", levelValue, sizeof(levelValue))) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_log_level_request\"}");
        return;
    }

    char* moduleEnd = nullptr;
    const unsigned long parsedModule = strtoul(moduleValue, &moduleEnd, 10);
    if (moduleEnd == moduleValue || *moduleEnd != '\0' || parsedModule > UINT16_MAX) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_log_module\"}");
        return;
    }

    LogLevel level;
    if (strcmp(levelValue, "debug") == 0) {
        level = LogLevel::Debug;
    } else if (strcmp(levelValue, "info") == 0) {
        level = LogLevel::Info;
    } else {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_log_level\"}");
        return;
    }

    bool allowed = false;
    for (const WebLogModuleOption& option : kWebLogModules) {
        if (option.id == (LogModuleId)parsedModule) {
            allowed = true;
            break;
        }
    }
    const bool updated = allowed && logHubSvc_->setModuleMinLevel(logHubSvc_->ctx,
                                                                  (LogModuleId)parsedModule,
                                                                  level);
    sendJson_(client,
              updated ? "200 OK" : "400 Bad Request",
              updated ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"log_module_unavailable\"}");
}

void WifiProvisioningModule::startLightPortal_()
{
    if (portalHttpActive_) return;
    portalServer_.begin();
    portalHttpActive_ = true;
    LOGI("Provisioning light HTTP started on port 80 assets=embedded");
}

void WifiProvisioningModule::stopLightPortal_()
{
    if (!portalHttpActive_) return;
    portalServer_.stop();
    portalHttpActive_ = false;
}

void WifiProvisioningModule::handleLightPortalClient_()
{
    if (!portalHttpActive_) return;

    WiFiClient client = portalServer_.accept();
    if (!client) return;

    client.setTimeout(250);
    const bool haveLine = readRequestLine_(client, portalReqLine_, sizeof(portalReqLine_));
    if (!haveLine) {
        client.stop();
        return;
    }

    const char* target = nullptr;
    if (strncmp(portalReqLine_, "GET ", 4) == 0) {
        snprintf(portalMethod_, sizeof(portalMethod_), "GET");
        target = portalReqLine_ + 4;
    } else if (strncmp(portalReqLine_, "POST ", 5) == 0) {
        snprintf(portalMethod_, sizeof(portalMethod_), "POST");
        target = portalReqLine_ + 5;
    } else if (strncmp(portalReqLine_, "HEAD ", 5) == 0) {
        snprintf(portalMethod_, sizeof(portalMethod_), "HEAD");
        target = portalReqLine_ + 5;
    }

    if (!target) {
        sendPlain_(client, "405 Method Not Allowed", "Method not allowed");
        client.stop();
        return;
    }

    size_t pathLen = 0;
    while (target[pathLen] != '\0' && target[pathLen] != ' ' && pathLen < (sizeof(portalPath_) - 1U)) {
        portalPath_[pathLen] = target[pathLen];
        ++pathLen;
    }
    portalPath_[pathLen] = '\0';

    char* query = strchr(portalPath_, '?');
    if (query) {
        *query = '\0';
        ++query;
    }

    size_t contentLen = 0U;
    // A custom same-origin browser header prevents unsolicited HTML-form
    // submissions from changing the pairing token. This is not a substitute
    // for HTTP authentication on an untrusted or public network.
    bool tokenUpdateHeader = false;
    bool nextionRestartHeader = false;
    portalNextionFilename_[0] = '\0';
    while (readHeaderLine_(client, portalBody_, sizeof(portalBody_))) {
        if (portalBody_[0] == '\0') {
            break;
        }
        static constexpr char TokenWriteHeader[] = "X-Flowio-Token-Update:";
        if (strncasecmp(portalBody_, TokenWriteHeader, sizeof(TokenWriteHeader) - 1U) == 0) {
            const char* value = portalBody_ + sizeof(TokenWriteHeader) - 1U;
            while (*value == ' ' || *value == '\t') ++value;
            tokenUpdateHeader = value[0] == '1' && value[1] == '\0';
        }
        static constexpr char NextionRestartHeader[] = "X-Flowio-Nextion-Restart:";
        if (strncasecmp(portalBody_, NextionRestartHeader,
                        sizeof(NextionRestartHeader) - 1U) == 0) {
            const char* value = portalBody_ + sizeof(NextionRestartHeader) - 1U;
            while (*value == ' ' || *value == '\t') ++value;
            nextionRestartHeader = value[0] == '1' && value[1] == '\0';
        }
        if (strncasecmp(portalBody_, "X-Flowio-TFT-Name:", 18) == 0) {
            const char* value = portalBody_ + 18;
            while (*value == ' ' || *value == '\t') ++value;
            snprintf(portalNextionFilename_, sizeof(portalNextionFilename_), "%s", value);
        }
        if (strncasecmp(portalBody_, "Content-Length:", 15) == 0) {
            const char* value = portalBody_ + 15;
            while (*value == ' ' || *value == '\t') ++value;
            contentLen = (size_t)strtoul(value, nullptr, 10);
        }
    }

    portalBody_[0] = '\0';
    if (strcmp(portalMethod_, "POST") == 0) {
        if (strcmp(portalPath_, "/api/fcd/udp/token") == 0) {
            if (!tokenUpdateHeader) {
                sendJson_(client, "403 Forbidden", "{\"ok\":false,\"error\":\"token_update_header_required\"}");
            } else if (contentLen == 0U || !readRequestBody_(client, contentLen, portalBody_, sizeof(portalBody_))) {
                sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_token_request\"}");
            } else {
                saveUdpToken_(client, portalBody_);
            }
            client.clear();
            client.stop();
            return;
        }
        if (strcmp(portalPath_, "/api/system/nextion/restart") == 0) {
            // Require a custom same-origin browser header to prevent an
            // unsolicited HTML form from restarting the attached screen.
            if (!nextionRestartHeader) {
                sendJson_(client, "403 Forbidden",
                          "{\"ok\":false,\"error\":\"nextion_restart_header_required\"}");
            } else {
                // The HMI service owns the UART mutex and rejects requests
                // while an ESP32 overlay or Nextion TFT OTA is in progress.
                const bool sent = hmiSvc_ && hmiSvc_->restartNextion &&
                                  hmiSvc_->restartNextion(hmiSvc_->ctx);
                sendJson_(client, sent ? "202 Accepted" : "503 Service Unavailable",
                          sent ? "{\"ok\":true,\"nextion_restart_sent\":true}"
                               : "{\"ok\":false,\"error\":\"nextion_uart_busy_or_unavailable\"}");
            }
            client.clear();
            client.stop();
            return;
        }
        if (strcmp(portalPath_, "/api/system/firmware/pull") == 0) {
            handleFirmwarePull_(client, contentLen);
            client.clear();
            client.stop();
            return;
        }
        if (strcmp(portalPath_, "/api/system/firmware") == 0) {
            handleFirmwareUpload_(client, contentLen);
            client.clear();
            client.stop();
            return;
        }
        if (strcmp(portalPath_, "/api/system/nextion-firmware/pull") == 0) {
            handleNextionFirmwarePull_(client, contentLen);
            client.clear();
            client.stop();
            return;
        }
        if (strcmp(portalPath_, "/api/system/nextion-firmware") == 0) {
            handleNextionFirmwareUpload_(client, contentLen);
            client.clear();
            client.stop();
            return;
        }
    }

    if (contentLen > 0U && !readRequestBody_(client, contentLen, portalBody_, sizeof(portalBody_))) {
        sendPlain_(client, "413 Payload Too Large", "Payload too large");
        client.stop();
        return;
    }

    (void)handleLightPortalRequest_(client, portalMethod_, portalPath_, query, portalBody_);
    client.clear();
    client.stop();
}

bool WifiProvisioningModule::handleLightPortalRequest_(WiFiClient& client,
                                                       const char* method,
                                                       const char* path,
                                                       const char* query,
                                                       const char* body)
{
    const bool isGet = method && strcmp(method, "GET") == 0;
    const bool isPost = method && strcmp(method, "POST") == 0;
    const bool isHead = method && strcmp(method, "HEAD") == 0;
    if (!path || path[0] == '\0') {
        path = "/";
    }

    if ((isGet || isHead) && (strcmp(path, "/") == 0 || strcmp(path, "/webinterface") == 0 ||
                              strcmp(path, "/webinterface/") == 0 ||
                              strcmp(path, "/generate_204") == 0 ||
                              strcmp(path, "/gen_204") == 0 ||
                              strcmp(path, "/hotspot-detect.html") == 0 ||
                              strcmp(path, "/connecttest.txt") == 0 ||
                              strcmp(path, "/ncsi.txt") == 0)) {
        if (!sendEmbeddedAsset_(client, "/webinterface/light.html")) {
            sendPortalFallbackPage_(client, nullptr, false);
        }
        return true;
    }

    if ((isGet || isHead) && strcmp(path, "/webinterface/light.css") == 0) {
        if (!sendEmbeddedAsset_(client, "/webinterface/light.css")) {
            sendPlain_(client, "404 Not Found", "Not found");
        }
        return true;
    }
    if ((isGet || isHead) && strcmp(path, "/webinterface/light.js") == 0) {
        if (!sendEmbeddedAsset_(client, "/webinterface/light.js")) {
            sendPlain_(client, "404 Not Found", "Not found");
        }
        return true;
    }
    if ((isGet || isHead) && strcmp(path, "/webinterface/logo-flowio.png") == 0) {
        if (!sendEmbeddedAsset_(client, "/webinterface/logo-flowio.png")) {
            sendPlain_(client, "404 Not Found", "Not found");
        }
        return true;
    }

    if ((isGet || isHead) && strcmp(path, "/api/web/meta") == 0) {
        sendWebMetaJson_(client);
        return true;
    }
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
    if ((isGet || isHead) && strcmp(path, "/api/fcd/udp/token") == 0) {
        sendUdpTokenStatusJson_(client);
        return true;
    }
#endif
#if defined(FLOW_PROFILE_FLOW_CONNECT_DISPLAY)
    if ((isGet || isHead) && strcmp(path, "/api/logs") == 0) {
        sendWebLogs_(client, query);
        return true;
    }
    if ((isGet || isHead) && strcmp(path, "/api/log-levels") == 0) {
        sendLogLevels_(client);
        return true;
    }
    if (isPost && strcmp(path, "/api/log-levels") == 0) {
        setLogLevel_(client, body);
        return true;
    }
#endif
    if ((isGet || isHead) && strcmp(path, "/api/wifi/config") == 0) {
        sendWifiConfigJson_(client);
        return true;
    }
    if ((isGet || isHead) && strcmp(path, "/api/wifi/ap") == 0) {
        sendApStatusJson_(client);
        return true;
    }
    if ((isGet || isHead) && strcmp(path, "/api/wifi/scan") == 0) {
        sendWifiScanJson_(client);
        return true;
    }
    if (isPost && strcmp(path, "/api/wifi/scan") == 0) {
        bool requested = false;
        if (wifiSvc_ && wifiSvc_->requestScan) {
            requested = wifiSvc_->requestScan(wifiSvc_->ctx, true);
        }
        sendJson_(client,
                  requested ? "202 Accepted" : "503 Service Unavailable",
                  requested ? "{\"ok\":true,\"accepted\":true}"
                            : "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"wifi.scan.start\"}}");
        return true;
    }
    if (isPost && strcmp(path, "/api/wifi/config") == 0) {
        const bool ok = handleSaveRequest_(body);
        sendSaveResponse_(client, ok);
        return true;
    }
    if (isPost && strcmp(path, "/api/system/reboot") == 0) {
        schedulePortalReboot_(800U);
        sendJson_(client, "202 Accepted", "{\"ok\":true,\"reboot_scheduled\":true}");
        return true;
    }
    if ((isGet || isHead) && strcmp(path, "/save") == 0) {
        const bool ok = handleSaveRequest_(query);
        sendPortalFallbackPage_(client,
                                ok ? "Configuration WiFi enregistree. Redemarrage en cours."
                                   : "Impossible d'enregistrer cette configuration WiFi.",
                                ok);
        return true;
    }

    sendPlain_(client, "404 Not Found", "Not found");
    return false;
}

void WifiProvisioningModule::sendHttpHeader_(WiFiClient& client, const char* status, const char* contentType)
{
    client.print(F("HTTP/1.1 "));
    client.print(status ? status : "200 OK");
    client.print(F("\r\nContent-Type: "));
    client.print(contentType ? contentType : "text/html; charset=utf-8");
    client.print(F("\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"));
}

void WifiProvisioningModule::sendJson_(WiFiClient& client, const char* status, const char* body)
{
    sendHttpHeader_(client, status ? status : "200 OK", "application/json");
    client.print(body ? body : "{\"ok\":true}");
}

void WifiProvisioningModule::sendPlain_(WiFiClient& client, const char* status, const char* body)
{
    sendHttpHeader_(client, status ? status : "200 OK", "text/plain; charset=utf-8");
    client.print(body ? body : "");
}

bool WifiProvisioningModule::sendEmbeddedAsset_(WiFiClient& client, const char* path)
{
    const ProvisioningPortalAssets::Asset* asset = ProvisioningPortalAssets::find(path);
    if (!asset) return false;

    client.print(F("HTTP/1.1 200 OK\r\nContent-Type: "));
    client.print(asset->contentType);
    client.print(F("\r\nCache-Control: no-store\r\nConnection: close\r\n"));
    client.print(F("Content-Encoding: gzip\r\nVary: Accept-Encoding\r\nContent-Length: "));
    client.print((unsigned long)asset->size);
    client.print(F("\r\n\r\n"));

    size_t offset = 0U;
    while (offset < asset->size) {
        const size_t chunkSize = (asset->size - offset < sizeof(portalFileBuf_))
                                     ? asset->size - offset
                                     : sizeof(portalFileBuf_);
        memcpy(portalFileBuf_, asset->data + offset, chunkSize);
        const size_t written = client.write(portalFileBuf_, chunkSize);
        if (written != chunkSize) break;
        offset += written;
    }
    return offset == asset->size;
}

void WifiProvisioningModule::setEsp32OtaScreen_(bool active)
{
    if (!hmiSvc_ && services_) hmiSvc_ = services_->get<HmiService>(ServiceId::Hmi);
    if (!hmiSvc_ || !hmiSvc_->setFirmwareUpdateScreen) return;
    const bool ok = hmiSvc_->setFirmwareUpdateScreen(hmiSvc_->ctx, active);
    LOGI("RemoteDisplay ESP32 OTA Nextion screen active=%u ok=%u",
         active ? 1U : 0U, ok ? 1U : 0U);
}

// RemoteDisplay does not have external PSRAM. Pull the manifest-selected image
// from the existing LAN release server and write the inactive OTA partition in
// 256-byte pieces. All traffic and progress belong to THIS one HTTP exchange;
// the Flow.io ESP32-S3 is not a firmware proxy.
static bool validOtaArtifactPath(const char* path, const char* filename) {
    if (!path || !filename || *path != '/') return false;
    const char* last = strrchr(path, '/');
    if (!last || strcmp(last + 1, filename) != 0) return false;
    for (const char* start = path + 1; start <= last;) {
        const char* end = strchr(start, '/');
        if (!end) return false;
        const size_t n = (size_t)(end - start);
        if (!n || (n == 1U && start[0] == '.') ||
            (n == 2U && start[0] == '.' && start[1] == '.')) return false;
        for (const char* p = start; p < end; ++p) {
            const char c = *p;
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
        }
        start = end + 1;
    }
    return true;
}

void WifiProvisioningModule::handleFirmwarePull_(WiFiClient& client, size_t contentLength)
{
    if (contentLength < 32U || contentLength >= sizeof(portalBody_) ||
        !readRequestBody_(client, contentLength, portalBody_, sizeof(portalBody_))) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_request\"}");
        return;
    }
    StaticJsonDocument<768> request;
    if (deserializeJson(request, portalBody_)) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_json\"}");
        return;
    }
    const char* url = request["url"] | "";
    const char* name = request["filename"] | "";
    const char* expectedSha = request["sha256"] | "";
    const size_t expectedSize = request["size"].as<size_t>();
    // OTA slots are 0x180000 bytes on the 4-MB RemoteDisplay partition map.
    if (!request["size"].is<uint32_t>() ||
        expectedSize < 4096U || expectedSize > 0x180000U ||
        strlen(url) >= 256U || strlen(name) >= 96U ||
        strlen(expectedSha) != 64U) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_metadata\"}");
        return;
    }
    for (size_t i = 0; i < 64U; ++i) {
        if (!((expectedSha[i] >= '0' && expectedSha[i] <= '9') ||
              (expectedSha[i] >= 'a' && expectedSha[i] <= 'f'))) {
            sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_sha256\"}");
            return;
        }
    }

    // Only canonical release files at private IPv4 LAN hosts are eligible:
    // no credentials, redirects, DNS, noncanonical artifact paths or query strings.
    constexpr const char* prefix = "FlowIO_RemoteDisplay_ESP32-";
    const size_t prefixLength = strlen(prefix);
    const size_t nameLength = strlen(name);
    if (strncmp(name, prefix, prefixLength) != 0 ||
        nameLength <= prefixLength + 4U ||
        strcmp(name + nameLength - 4U, ".bin") != 0) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_filename\"}");
        return;
    }
    unsigned dots = 0U;
    bool digitInSegment = false;
    bool versionValid = true;
    for (size_t i = prefixLength; i < nameLength - 4U; ++i) {
        const char ch = name[i];
        if (ch >= '0' && ch <= '9') digitInSegment = true;
        else if (ch == '.' && digitInSegment && dots < 2U) {
            ++dots;
            digitInSegment = false;
        } else versionValid = false;
    }
    if (!versionValid || dots != 2U || !digitInSegment ||
        strncmp(url, "http://", 7) != 0 ||
        strpbrk(url, "@?#%\\") != nullptr) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_url\"}");
        return;
    }
    const char* authority = url + 7;
    const char* uri = strchr(authority, '/');
    if (!uri || uri == authority || (size_t)(uri - authority) >= 64U) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_host\"}");
        return;
    }
    char authorityText[64] = {};
    memcpy(authorityText, authority, (size_t)(uri - authority));
    char* portText = strchr(authorityText, ':');
    if (portText) {
        *portText++ = '\0';
        if (!*portText) {
            sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_port\"}");
            return;
        }
        unsigned long port = 0;
        for (const char* p = portText; *p; ++p) {
            if (*p < '0' || *p > '9') { port = 0; break; }
            port = port * 10U + (unsigned)(*p - '0');
            if (port > 65535U) break;
        }
        if (port == 0U || port > 65535U) {
            sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_port\"}");
            return;
        }
    }
    IPAddress releaseHost;
    if (!releaseHost.fromString(authorityText) ||
        !(releaseHost[0] == 10U ||
          (releaseHost[0] == 172U && releaseHost[1] >= 16U && releaseHost[1] <= 31U) ||
          (releaseHost[0] == 192U && releaseHost[1] == 168U))) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"release_host_not_private_lan\"}");
        return;
    }
    if (!validOtaArtifactPath(uri, name)) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_pull_path\"}");
        return;
    }

    WiFiClient sourceClient;
    HTTPClient http;
    http.setTimeout(30000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (!http.begin(sourceClient, String(url))) {
        sendJson_(client, "502 Bad Gateway", "{\"ok\":false,\"error\":\"release_connection_failed\"}");
        return;
    }
    const int httpStatus = http.GET();
    if (httpStatus != HTTP_CODE_OK || http.getSize() != (int)expectedSize) {
        LOGW("Remote firmware pull rejected http=%d length=%d expected=%lu",
             httpStatus, http.getSize(), (unsigned long)expectedSize);
        http.end();
        sendJson_(client, "502 Bad Gateway", "{\"ok\":false,\"error\":\"release_size_or_http_mismatch\"}");
        return;
    }
    if (!Update.begin(expectedSize, U_FLASH)) {
        http.end();
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"firmware_not_accepted\"}");
        return;
    }

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    if (mbedtls_sha256_starts(&sha, 0) != 0) {
        mbedtls_sha256_free(&sha);
        Update.abort();
        http.end();
        sendJson_(client, "500 Internal Server Error", "{\"ok\":false,\"error\":\"sha256_initialization_failed\"}");
        return;
    }
    // The local Nextion is independent of the ESP32 Flash operation.
    // A drawing failure must never abort a valid firmware update.
    setEsp32OtaScreen_(true);
    // A single streaming response carries all genuine progress. No status
    // polling and no extra network requests while Flash is being written.
    client.print(F("HTTP/1.1 200 OK\r\nContent-Type: application/x-ndjson\r\n"
                   "Cache-Control: no-store\r\nConnection: close\r\n"
                   "X-Content-Type-Options: nosniff\r\n\r\n"));
    WiFiClient* source = http.getStreamPtr();
    const uint32_t startedMs = millis();
    uint32_t lastDataMs = startedMs;
    size_t written = 0U;
    unsigned lastReported = 0U;
    const char* failure = nullptr;
    while (written < expectedSize) {
        if ((uint32_t)(millis() - startedMs) > 600000U ||
            (uint32_t)(millis() - lastDataMs) > 30000U ||
            !client.connected()) {
            failure = "pull_timeout_or_browser_disconnected";
            break;
        }
        const int available = source ? source->available() : 0;
        if (available <= 0) {
            if (!source || !source->connected()) {
                failure = "release_download_interrupted";
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }
        const size_t remaining = expectedSize - written;
        size_t count = (size_t)available;
        if (count > sizeof(portalFileBuf_)) count = sizeof(portalFileBuf_);
        if (count > remaining) count = remaining;
        const int received = source->read(portalFileBuf_, count);
        if (received <= 0) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }
        if (mbedtls_sha256_update(&sha, portalFileBuf_, (size_t)received) != 0 ||
            Update.write(portalFileBuf_, (size_t)received) != (size_t)received) {
            failure = "firmware_flash_write_failed";
            break;
        }
        written += (size_t)received;
        lastDataMs = millis();
        const unsigned percent = (unsigned)((written * 100U) / expectedSize);
        if (percent >= lastReported + 5U || written == expectedSize) {
            lastReported = percent;
            client.printf("{\"phase\":\"upload\",\"sent\":%lu,\"total\":%lu}\n",
                          (unsigned long)written, (unsigned long)expectedSize);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    unsigned char digest[32] = {};
    if (!failure && mbedtls_sha256_finish(&sha, digest) != 0) failure = "sha256_failed";
    mbedtls_sha256_free(&sha);
    http.end();
    if (!failure) {
        char digestText[65] = {};
        constexpr char hex[] = "0123456789abcdef";
        for (size_t i = 0; i < sizeof(digest); ++i) {
            digestText[i * 2U] = hex[digest[i] >> 4U];
            digestText[i * 2U + 1U] = hex[digest[i] & 15U];
        }
        if (strcmp(digestText, expectedSha) != 0) failure = "sha256_mismatch";
    }
    if (!failure && !Update.end(false)) failure = "invalid_firmware_image";
    if (failure) {
        Update.abort();
        setEsp32OtaScreen_(false);
        LOGE("Remote firmware pull aborted reason=%s received=%lu/%lu",
             failure, (unsigned long)written, (unsigned long)expectedSize);
        client.printf("{\"phase\":\"error\",\"error\":\"%s\"}\n", failure);
        return;
    }
    LOGI("Remote firmware pull verified size=%lu, reboot scheduled",
         (unsigned long)written);
    client.printf("{\"phase\":\"accepted\",\"sent\":%lu,\"total\":%lu}\n",
                  (unsigned long)written, (unsigned long)expectedSize);
    client.flush();
    // ESP32 reboot does not reboot the independent Nextion. Restore the
    // previously active HMI page while this process still owns its UART.
    setEsp32OtaScreen_(false);
    schedulePortalReboot_(1500U);
}

void WifiProvisioningModule::handleFirmwareUpload_(WiFiClient& client, size_t contentLength)
{
    if (contentLength == 0U) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"empty_firmware\"}");
        return;
    }

    if (!Update.begin(contentLength, U_FLASH)) {
        LOGW("Web firmware update rejected size=%lu reason=%s",
             (unsigned long)contentLength,
             Update.errorString());
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"firmware_not_accepted\"}");
        return;
    }

    // Displaying status is best-effort; do not make a working ESP32 OTA
    // depend on the presence or responsiveness of the Nextion.
    setEsp32OtaScreen_(true);
    // Permit short Wi-Fi congestion stalls without aborting a valid OTA.
    // Timeouts are safety bounds, not inputs to a synthetic progress bar.
    constexpr uint32_t UploadIdleTimeoutMs = 30000U;
    constexpr uint32_t UploadTotalTimeoutMs = 600000U;
    const uint32_t uploadStartedMs = millis();
    uint32_t lastDataMs = uploadStartedMs;
    size_t received = 0U;
    size_t lastProgressLog = 0U;
    LOGI("Web firmware update started size=%lu",
         (unsigned long)contentLength);

    while (received < contentLength) {
        if ((uint32_t)(millis() - uploadStartedMs) >= UploadTotalTimeoutMs ||
            (uint32_t)(millis() - lastDataMs) >= UploadIdleTimeoutMs ||
            !client.connected()) {
            Update.abort();
            setEsp32OtaScreen_(false);
            LOGW("Web firmware update interrupted received=%lu/%lu",
                 (unsigned long)received,
                 (unsigned long)contentLength);
            sendJson_(client, "408 Request Timeout", "{\"ok\":false,\"error\":\"upload_interrupted\"}");
            return;
        }

        const int available = client.available();
        if (available <= 0) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }

        const size_t remaining = contentLength - received;
        const size_t chunkCapacity = sizeof(portalFileBuf_);
        const size_t chunkSize = ((size_t)available < remaining)
                                     ? (((size_t)available < chunkCapacity) ? (size_t)available : chunkCapacity)
                                     : ((remaining < chunkCapacity) ? remaining : chunkCapacity);
        const int bytesRead = client.read(portalFileBuf_, chunkSize);
        if (bytesRead <= 0) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }

        const size_t bytesWritten = Update.write(portalFileBuf_, (size_t)bytesRead);
        if (bytesWritten != (size_t)bytesRead) {
            LOGE("Web firmware update write failed at=%lu reason=%s",
                 (unsigned long)received,
                 Update.errorString());
            Update.abort();
            setEsp32OtaScreen_(false);
            sendJson_(client, "500 Internal Server Error", "{\"ok\":false,\"error\":\"flash_write_failed\"}");
            return;
        }

        received += bytesWritten;
        lastDataMs = millis();
        const size_t progressPercent = (received * 100U) / contentLength;
        if (progressPercent >= lastProgressLog + 10U) {
            lastProgressLog = progressPercent - (progressPercent % 10U);
            LOGI("Web firmware update progress=%u%%", (unsigned)lastProgressLog);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    if (!Update.end(false)) {
        setEsp32OtaScreen_(false);
        LOGE("Web firmware update validation failed reason=%s", Update.errorString());
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_firmware_image\"}");
        return;
    }

    LOGI("Web firmware update complete size=%lu; reboot scheduled",
         (unsigned long)received);
    sendJson_(client, "202 Accepted", "{\"ok\":true,\"reboot_scheduled\":true}");
    setEsp32OtaScreen_(false);
    schedulePortalReboot_(1500U);
}

// Flow.io remote-display Nextion OTA: fetch the manifest-selected TFT on the
// RemoteDisplay itself; never require a browser-local .tft or CORS on the
// unchanged release HTTP server. The remote ESP32 has no PSRAM large enough
// for a 7-inch TFT. Perform a FIRST streaming SHA-256 verification before
// issuing any Nextion "whmi-wri" UART command, then reopen the same canonical
// URL and stream 4096-byte UART-acknowledged packets via the existing driver.
// Verify the second pass as well; do not claim success if the file changed.
void WifiProvisioningModule::handleNextionFirmwarePull_(WiFiClient& client, size_t contentLength)
{
    // This privileged, destructive UART endpoint is not a browser API.
    // The TCP source must be the SAME ESP32-S3 authenticated by the UDP
    // pairing. An arbitrary LAN browser cannot initiate a TFT Flash.
    char pairedFlowioIp[16]{};
    const IPAddress sourceIp = client.remoteIP();
    IPAddress pairedIp;
    if (!hmiSvc_ || !hmiSvc_->getPairedFlowioIp ||
        !hmiSvc_->getPairedFlowioIp(hmiSvc_->ctx, pairedFlowioIp,
                                   sizeof(pairedFlowioIp)) ||
        !pairedIp.fromString(pairedFlowioIp) || sourceIp != pairedIp) {
        sendJson_(client, "403 Forbidden",
                  "{\"ok\":false,\"error\":\"remote_tft_http_source_not_paired\"}");
        return;
    }
    static constexpr size_t MinTftSize = 256U;
    static constexpr size_t MaxTftSize = 8U * 1024U * 1024U;
    if (contentLength < 32U || contentLength >= sizeof(portalBody_) ||
        !readRequestBody_(client, contentLength, portalBody_, sizeof(portalBody_))) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_request\"}");
        return;
    }
    StaticJsonDocument<768> request;
    if (deserializeJson(request, portalBody_)) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_json\"}");
        return;
    }
    const char* url = request["url"] | "";
    const char* filename = request["filename"] | "";
    const char* expectedSha = request["sha256"] | "";
    // The remote recovery override is explicit and bound to the exact TFT
    // model named in the selected, SHA-256-verified release artifact.
    const char* recoveryModel = request["recovery_model"] | "";
    const bool recoveryRequested = recoveryModel[0] != '\0';
    const size_t imageSize = request["size"].as<size_t>();
    if (!request["size"].is<uint32_t>() || imageSize < MinTftSize ||
        imageSize > MaxTftSize || strlen(url) >= 256U ||
        strlen(filename) >= 96U || strlen(expectedSha) != 64U) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_metadata\"}");
        return;
    }
    for (size_t i = 0U; i < 64U; ++i) {
        const char ch = expectedSha[i];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) {
            sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_sha256\"}");
            return;
        }
    }
    // Never use a manifest filename to override the actual UART display
    // identity. A 5-inch/7-inch TFT can share image content but NOT the model
    // identifier baked into its TFT header.
    char requestedModel[HMI_DISPLAY_MODEL_TEXT_MAX]{};
    char requestedVersion[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    HmiDisplayIdentity physical{};
    if (!parseNextionArtifactFilename(filename, requestedModel,
                                      sizeof(requestedModel),
                                      requestedVersion,
                                      sizeof(requestedVersion))) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"canonical_tft_filename_required\"}");
        return;
    }
    if (!hmiSvc_ || !hmiSvc_->uploadNextionFirmware ||
        !hmiSvc_->getLocalDisplayIdentity) {
        sendJson_(client, "503 Service Unavailable",
                  "{\"ok\":false,\"error\":\"nextion_update_unavailable\"}");
        return;
    }
    if (!NextionTftRecovery::supportedModel(requestedModel) ||
        (recoveryRequested && strcmp(recoveryModel, requestedModel) != 0)) {
        sendJson_(client, "409 Conflict",
                  "{\"ok\":false,\"error\":\"tft_recovery_model_mismatch\"}");
        return;
    }
    const bool physicalKnown = hmiSvc_->getLocalDisplayIdentity(hmiSvc_->ctx, &physical) &&
                               physical.compatibility[0] != '\0';
    if (!NextionTftRecovery::allowed(physicalKnown ? &physical : nullptr,
                                    requestedModel, recoveryRequested)) {
        if (physicalKnown) {
            sendJson_(client, "409 Conflict",
                      "{\"ok\":false,\"error\":\"tft_model_mismatch\"}");
        } else {
            sendJson_(client, "503 Service Unavailable",
                      "{\"ok\":false,\"error\":\"nextion_model_not_detected\"}");
        }
        return;
    }
    if (!physicalKnown) {
        LOGW("Remote Nextion TFT explicit recovery model=%s version=%s; "
             "physical UART identity unavailable (DATA ERROR / first use)",
             requestedModel, requestedVersion);
    }

    // Restrict HTTP fetches to canonical artifact paths on a private IPv4 LAN server. Explicit
    // port is permitted; DNS, redirects, credentials and query are forbidden.
    if (strncmp(url, "http://", 7U) != 0 ||
        strpbrk(url, "@?#%\\") != nullptr) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_url\"}");
        return;
    }
    const char* authority = url + 7U;
    const char* path = strchr(authority, '/');
    if (!path || path == authority || (size_t)(path - authority) >= 64U) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_host\"}");
        return;
    }
    char authorityText[64]{};
    memcpy(authorityText, authority, (size_t)(path - authority));
    char* portText = strchr(authorityText, ':');
    if (portText) {
        *portText++ = '\0';
        if (!*portText) {
            sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_port\"}");
            return;
        }
        unsigned long port = 0U;
        for (const char* q = portText; *q; ++q) {
            if (*q < '0' || *q > '9') { port = 0U; break; }
            port = port * 10U + (unsigned)(*q - '0');
            if (port > 65535U) break;
        }
        if (port == 0U || port > 65535U) {
            sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_port\"}");
            return;
        }
    }
    IPAddress releaseHost;
    if (!releaseHost.fromString(authorityText) ||
        !(releaseHost[0] == 10U ||
          (releaseHost[0] == 172U && releaseHost[1] >= 16U && releaseHost[1] <= 31U) ||
          (releaseHost[0] == 192U && releaseHost[1] == 168U))) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"tft_release_host_not_private_lan\"}");
        return;
    }
    if (!validOtaArtifactPath(path, filename)) {
        sendJson_(client, "400 Bad Request", "{\"ok\":false,\"error\":\"invalid_tft_pull_path\"}");
        return;
    }

    WiFiClient sourceClient;
    HTTPClient http;
    http.setReuse(false);
    http.setConnectTimeout(7000);
    http.setTimeout(30000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    auto openImage = [&]() -> bool {
        if (!http.begin(sourceClient, String(url))) return false;
        const int status = http.GET();
        if (status != HTTP_CODE_OK || http.getSize() != (int)imageSize) {
            LOGW("Remote Nextion HTTP TFT mismatch status=%d length=%d expected=%lu",
                 status, http.getSize(), (unsigned long)imageSize);
            http.end();
            return false;
        }
        return true;
    };
    if (!openImage()) {
        sendJson_(client, "502 Bad Gateway", "{\"ok\":false,\"error\":\"tft_release_http_or_size_mismatch\"}");
        return;
    }

    // NDJSON response lets the parent page show truthful progress without
    // making ANY independent status/network requests during TFT programming.
    client.print(F("HTTP/1.1 200 OK\r\nContent-Type: application/x-ndjson\r\n"
                   "Cache-Control: no-store\r\nConnection: close\r\n"
                   "X-Content-Type-Options: nosniff\r\n\r\n"));
    auto report = [&](const char* phase, size_t confirmed) {
        if (client.connected()) {
            client.printf("{\"phase\":\"%s\",\"sent\":%lu,\"total\":%lu}\n",
                          phase, (unsigned long)confirmed, (unsigned long)imageSize);
        }
    };
    auto failStream = [&](const char* reason) {
        LOGE("Remote Nextion TFT pull failed reason=%s model=%s", reason, requestedModel);
        if (client.connected()) {
            client.printf("{\"phase\":\"error\",\"error\":\"%s\"}\n", reason);
        }
    };

    // FIRST pass: stream and hash before entering the irreversible UART OTA.
    mbedtls_sha256_context verify;
    mbedtls_sha256_init(&verify);
    const bool hashStarted = mbedtls_sha256_starts(&verify, 0) == 0;
    if (!hashStarted) {
        mbedtls_sha256_free(&verify);
        http.end();
        failStream("tft_sha256_init_failed");
        return;
    }
    WiFiClient* source = http.getStreamPtr();
    size_t verified = 0U;
    unsigned lastPercent = 0U;
    const uint32_t started = millis();
    uint32_t lastData = started;
    const char* failure = nullptr;
    while (verified < imageSize) {
        if (!client.connected() ||
            (uint32_t)(millis() - started) > 600000U ||
            (uint32_t)(millis() - lastData) > 30000U) {
            failure = "tft_preverify_timeout_or_browser_disconnected";
            break;
        }
        const int available = source ? source->available() : 0;
        if (available <= 0) {
            if (!source || !source->connected()) {
                failure = "tft_preverify_source_disconnected";
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }
        const size_t size = min((size_t)available, min((size_t)sizeof(portalFileBuf_), imageSize - verified));
        const int n = source->read(portalFileBuf_, size);
        if (n <= 0) { vTaskDelay(pdMS_TO_TICKS(1)); continue; }
        if (mbedtls_sha256_update(&verify, portalFileBuf_, (size_t)n) != 0) {
            failure = "tft_preverify_sha256_failed";
            break;
        }
        verified += (size_t)n;
        lastData = millis();
        const unsigned percent = (unsigned)((verified * 100U) / imageSize);
        if (percent >= lastPercent + 5U || verified == imageSize) {
            lastPercent = percent;
            report("verify", verified);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    unsigned char digest[32]{};
    if (!failure && mbedtls_sha256_finish(&verify, digest) != 0) {
        failure = "tft_preverify_sha256_failed";
    }
    mbedtls_sha256_free(&verify);
    http.end();
    if (failure) { failStream(failure); return; }
    char digestText[65]{};
    constexpr char hex[] = "0123456789abcdef";
    for (size_t i = 0U; i < sizeof(digest); ++i) {
        digestText[i * 2U] = hex[digest[i] >> 4U];
        digestText[i * 2U + 1U] = hex[digest[i] & 15U];
    }
    if (strcmp(digestText, expectedSha) != 0) {
        failStream("tft_preverify_sha256_mismatch");
        return;
    }
    report("verified", imageSize);
    if (!client.connected()) return;
    if (!openImage()) {
        failStream("tft_second_download_unavailable");
        return;
    }

    // SECOND pass: HmiFirmwareReadCallback is invoked once per UART packet
    // after the previous packet's 0x05 ACK. Report ACKED previous bytes just
    // before reading the next packet, never bytes merely accepted over Wi-Fi.
    struct TftStreamContext {
        WiFiClient* source;
        WiFiClient* reportClient;
        mbedtls_sha256_context* sha;
        size_t imageSize;
        size_t received = 0U;
        size_t lastReported = 0U;
        const char* failure = nullptr;
    };
    mbedtls_sha256_context transmittedHash;
    mbedtls_sha256_init(&transmittedHash);
    if (mbedtls_sha256_starts(&transmittedHash, 0) != 0) {
        mbedtls_sha256_free(&transmittedHash);
        http.end();
        failStream("tft_uart_sha256_init_failed");
        return;
    }
    TftStreamContext stream{http.getStreamPtr(), &client, &transmittedHash, imageSize};
    const HmiFirmwareReadCallback readTft = [](void* ctx, uint8_t* out,
                                               size_t len, uint32_t timeoutMs) -> bool {
        auto* transfer = static_cast<TftStreamContext*>(ctx);
        if (!transfer || !out || len == 0U || !transfer->source ||
            !transfer->reportClient || !transfer->reportClient->connected()) return false;
        const size_t acked = transfer->received;  // previous packet ACKed
        if (acked > transfer->lastReported &&
            ((acked * 100U) / transfer->imageSize >=
             (transfer->lastReported * 100U) / transfer->imageSize + 5U)) {
            transfer->lastReported = acked;
            transfer->reportClient->printf(
                "{\"phase\":\"upload\",\"sent\":%lu,\"total\":%lu}\n",
                (unsigned long)acked, (unsigned long)transfer->imageSize);
        }
        const uint32_t startedAt = millis();
        size_t filled = 0U;
        const uint32_t maxIdle = timeoutMs > 30000U ? timeoutMs : 30000U;
        while (filled < len) {
            if (!transfer->reportClient->connected() ||
                (uint32_t)(millis() - startedAt) >= maxIdle) {
                transfer->failure = "tft_uart_network_timeout";
                return false;
            }
            const int available = transfer->source->available();
            if (available <= 0) {
                if (!transfer->source->connected()) {
                    transfer->failure = "tft_uart_source_disconnected";
                    return false;
                }
                vTaskDelay(pdMS_TO_TICKS(1));
                continue;
            }
            const size_t count = min((size_t)available, len - filled);
            const int n = transfer->source->read(out + filled, count);
            if (n <= 0) { vTaskDelay(pdMS_TO_TICKS(1)); continue; }
            if (mbedtls_sha256_update(transfer->sha, out + filled, (size_t)n) != 0) {
                transfer->failure = "tft_uart_sha256_failed";
                return false;
            }
            filled += (size_t)n;
        }
        transfer->received += filled;
        return true;
    };
    const bool uartOk = hmiSvc_->uploadNextionFirmware(
        hmiSvc_->ctx, imageSize, readTft, &stream);
    unsigned char secondDigest[32]{};
    const bool secondHashOk =
        mbedtls_sha256_finish(&transmittedHash, secondDigest) == 0;
    mbedtls_sha256_free(&transmittedHash);
    http.end();
    if (!uartOk) {
        const char* uartFailure = hmiSvc_->getNextionUploadFailure
            ? hmiSvc_->getNextionUploadFailure(hmiSvc_->ctx) : nullptr;
        failStream(stream.failure ? stream.failure :
                   (uartFailure ? uartFailure : "tft_uart_upload_or_ack_failed"));
        return;
    }
    if (stream.received != imageSize || !secondHashOk ||
        memcmp(secondDigest, digest, sizeof(digest)) != 0) {
        // The TFT stream was already written; be explicit that the final
        // checksum failed rather than claiming the screen is updated.
        failStream("tft_second_pass_integrity_failed_after_uart");
        return;
    }
    report("accepted", imageSize);
    LOGI("Remote Nextion TFT upload completed model=%s size=%lu",
         requestedModel, (unsigned long)imageSize);
}

void WifiProvisioningModule::handleNextionFirmwareUpload_(WiFiClient& client, size_t contentLength)
{
    static constexpr size_t MinNextionFirmwareSize = 256U;
    static constexpr size_t MaxNextionFirmwareSize = 8U * 1024U * 1024U;
    if (contentLength < MinNextionFirmwareSize || contentLength > MaxNextionFirmwareSize) {
        sendJson_(client, "413 Payload Too Large", "{\"ok\":false,\"error\":\"tft_size_not_supported\"}");
        return;
    }
    if (!hmiSvc_ || !hmiSvc_->uploadNextionFirmware) {
        sendJson_(client, "503 Service Unavailable", "{\"ok\":false,\"error\":\"nextion_update_unavailable\"}");
        return;
    }

    // Filename-based model preflight: this checks the published release
    // naming contract, not the untrusted TFT binary's internal model header.
    char targetModel[HMI_DISPLAY_MODEL_TEXT_MAX]{};
    char tftVersion[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    if (!parseNextionArtifactFilename(portalNextionFilename_,
                                      targetModel, sizeof(targetModel),
                                      tftVersion, sizeof(tftVersion))) {
        sendJson_(client, "400 Bad Request",
                  "{\"ok\":false,\"error\":\"canonical_tft_filename_required\"}");
        return;
    }
    HmiDisplayIdentity connectedDisplay{};
    if (!hmiSvc_ || !hmiSvc_->getLocalDisplayIdentity ||
        !hmiSvc_->getLocalDisplayIdentity(hmiSvc_->ctx, &connectedDisplay)) {
        sendJson_(client, "503 Service Unavailable",
                  "{\"ok\":false,\"error\":\"nextion_model_not_detected\"}");
        return;
    }
    if (!isNextionDisplayCompatible(connectedDisplay, targetModel)) {
        LOGW("Nextion TFT model mismatch display=%s requested=%s version=%s",
             connectedDisplay.compatibility, targetModel, tftVersion);
        sendJson_(client, "409 Conflict",
                  "{\"ok\":false,\"error\":\"tft_model_mismatch\"}");
        return;
    }
    WiFiClient* sourceClient = &client;
    const HmiFirmwareReadCallback readFirmware = [](void* ctx,
                                                    uint8_t* out,
                                                    size_t len,
                                                    uint32_t timeoutMs) -> bool {
        WiFiClient* stream = static_cast<WiFiClient*>(ctx);
        if (!stream || !out || len == 0U) return false;
        const uint32_t startedAtMs = millis();
        size_t received = 0U;
        while (received < len) {
            const int available = stream->available();
            if (available <= 0) {
                if (!stream->connected() || (uint32_t)(millis() - startedAtMs) >= timeoutMs) return false;
                vTaskDelay(pdMS_TO_TICKS(1));
                continue;
            }
            const size_t remaining = len - received;
            const size_t count = ((size_t)available < remaining) ? (size_t)available : remaining;
            const int bytesRead = stream->read(out + received, count);
            if (bytesRead > 0) received += (size_t)bytesRead;
            else vTaskDelay(pdMS_TO_TICKS(1));
        }
        return true;
    };

    if (!hmiSvc_->uploadNextionFirmware(hmiSvc_->ctx,
                                        contentLength,
                                        readFirmware,
                                        sourceClient)) {
        LOGE("Web Nextion TFT upload failed size=%lu", (unsigned long)contentLength);
        sendJson_(client, "500 Internal Server Error", "{\"ok\":false,\"error\":\"nextion_upload_failed\"}");
        return;
    }

    LOGI("Web Nextion TFT upload complete size=%lu", (unsigned long)contentLength);
    sendJson_(client, "202 Accepted", "{\"ok\":true,\"nextion_restarting\":true}");
}

void WifiProvisioningModule::sendPortalFallbackPage_(WiFiClient& client, const char* message, bool success)
{
    sendHttpHeader_(client, "200 OK", "text/html; charset=utf-8");
    client.print(F("<!doctype html><html><head><meta charset=\"utf-8\">"
                   "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                   "<title>flow.io WiFi</title>"
                   "<style>body{font-family:system-ui,-apple-system,Segoe UI,sans-serif;margin:0;background:#f7f7f2;color:#17211c}"
                   "main{max-width:420px;margin:8vh auto;padding:24px}h1{font-size:24px;margin:0 0 8px}"
                   "p{line-height:1.45}.msg{padding:12px;border:1px solid #cbd5c8;background:#fff;margin:16px 0}"
                   "label{display:block;margin:14px 0 6px;font-weight:600}input{box-sizing:border-box;width:100%;font-size:18px;padding:12px;border:1px solid #9aa89d}"
                   "button{margin-top:18px;width:100%;font-size:18px;padding:12px;border:0;background:#166b52;color:#fff}</style></head><body><main>"
                   "<h1>flow.io</h1><p>Connexion au reseau WiFi de la piscine.</p>"));
    if (message && message[0] != '\0') {
        client.print(F("<div class=\"msg\" role=\"status\">"));
        client.print(message);
        if (success) {
            client.print(F("<br>Vous pouvez quitter ce reseau de configuration."));
        }
        client.print(F("</div>"));
    }
    client.print(F("<form action=\"/save\" method=\"get\">"
                   "<label for=\"ssid\">SSID WiFi</label><input id=\"ssid\" name=\"ssid\" maxlength=\"32\" autocomplete=\"off\" required>"
                   "<label for=\"pass\">Mot de passe</label><input id=\"pass\" name=\"pass\" maxlength=\"64\" type=\"password\" autocomplete=\"current-password\">"
                   "<button type=\"submit\">Enregistrer</button></form></main></body></html>"));
}

void WifiProvisioningModule::sendWebMetaJson_(WiFiClient& client)
{
    // Stable during one boot, different after an OTA reboot. The browser
    // can confirm restart without mistaking a live pre-reboot HTTP 200 for
    // a completed firmware upgrade.
    static const uint32_t bootSessionId = esp_random();
    char pairedFlowioIp[16] = {0};
    if (hmiSvc_ && hmiSvc_->getPairedFlowioIp) {
        (void)hmiSvc_->getPairedFlowioIp(hmiSvc_->ctx, pairedFlowioIp, sizeof(pairedFlowioIp));
    }
    char out[512] = {0};
    const int n = snprintf(out,
                           sizeof(out),
                           "{\"ok\":true,\"firmware_version\":\"%s\",\"profile\":\"%s\","
                           "\"profile_name\":\"%s\",\"product_name\":\"Remote Display\","
                           "\"boot_id\":%lu,\"paired_flowio_ip\":\"%s\","
                           "\"wifi_only\":true,"
                           "\"runtime_enabled\":false,\"config_browser_enabled\":false,"
                           "\"full_ui_enabled\":false,\"reboot_after_wifi_save\":true}",
                           FirmwareVersion::Full,
                           FLOW_BUILD_PROFILE_NAME,
                           FLOW_BUILD_PROFILE_NAME,
                           (unsigned long)bootSessionId,
                           pairedFlowioIp);
    sendJson_(client,
              (n > 0 && (size_t)n < sizeof(out)) ? "200 OK" : "500 Internal Server Error",
              (n > 0 && (size_t)n < sizeof(out))
                  ? out
                  : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"web.meta\"}}");
}

void WifiProvisioningModule::sendWifiConfigJson_(WiFiClient& client)
{
    bool enabled = wifiEnabled_;
    const char* ssid = "";
    const char* pass = "";
    char wifiJson[320] = {0};
    StaticJsonDocument<320> doc;
    if (cfgStore_ && cfgStore_->toJsonModule("wifi", wifiJson, sizeof(wifiJson), nullptr, false)) {
        const DeserializationError err = deserializeJson(doc, wifiJson);
        if (!err && doc.is<JsonObjectConst>()) {
            JsonObjectConst root = doc.as<JsonObjectConst>();
            enabled = root["enabled"] | true;
            ssid = root["ssid"] | "";
            pass = root["pass"] | "";
        }
    }

    (void)jsonEscape_(ssid, portalEscSsid_, sizeof(portalEscSsid_));
    (void)jsonEscape_(pass, portalEscPass_, sizeof(portalEscPass_));
    char out[320] = {0};
    const int n = snprintf(out,
                           sizeof(out),
                           "{\"ok\":true,\"enabled\":%s,\"ssid\":\"%s\",\"pass\":\"%s\"}",
                           enabled ? "true" : "false",
                           portalEscSsid_,
                           portalEscPass_);
    sendJson_(client,
              (n > 0 && (size_t)n < sizeof(out)) ? "200 OK" : "500 Internal Server Error",
              (n > 0 && (size_t)n < sizeof(out))
                  ? out
                  : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.config.get\"}}");
}

void WifiProvisioningModule::sendUdpTokenStatusJson_(WiFiClient& client)
{
    // Do not leak credentials through an HTTP GET. Decode the ConfigStore
    // value privately and return only whether a token is configured.
    if (!cfgStore_) {
        sendJson_(client, "503 Service Unavailable",
                  "{\"ok\":false,\"error\":\"config_store_unavailable\"}");
        return;
    }
    char values[112]{};
    StaticJsonDocument<128> doc;
    if (!cfgStore_->toJsonModule("fcd/udp", values, sizeof(values), nullptr, false) ||
        deserializeJson(doc, values) || !doc.is<JsonObjectConst>()) {
        sendJson_(client, "503 Service Unavailable",
                  "{\"ok\":false,\"error\":\"udp_token_unavailable\"}");
        return;
    }
    const char* token = doc["token"] | "";
    sendJson_(client, "200 OK",
              token[0] ? "{\"ok\":true,\"configured\":true}"
                       : "{\"ok\":true,\"configured\":false}");
}

void WifiProvisioningModule::saveUdpToken_(WiFiClient& client, const char* body)
{
    if (!cfgStore_ || !body) {
        sendJson_(client, "503 Service Unavailable",
                  "{\"ok\":false,\"error\":\"config_store_unavailable\"}");
        return;
    }

    char token[33]{};
    char clearText[4]{};
    const bool clear = getQueryParam_(body, "clear", clearText, sizeof(clearText)) &&
                       strcmp(clearText, "1") == 0;
    if (!clear && (!getQueryParam_(body, "token", token, sizeof(token)) ||
                   token[0] == '\0')) {
        sendJson_(client, "400 Bad Request",
                  "{\"ok\":false,\"error\":\"token_required_or_explicit_clear\"}");
        return;
    }

    // ASCII printable characters only; no embedded control bytes, no silent
    // overflow/truncation. Flow.io must use the exact same 1..32 bytes.
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(token); *p; ++p) {
        if (*p < 0x20U || *p > 0x7eU) {
            sendJson_(client, "400 Bad Request",
                      "{\"ok\":false,\"error\":\"invalid_token_characters\"}");
            return;
        }
    }

    char escaped[67]{};
    if (!jsonEscape_(token, escaped, sizeof(escaped))) {
        sendJson_(client, "400 Bad Request",
                  "{\"ok\":false,\"error\":\"invalid_token_encoding\"}");
        return;
    }
    char patch[112]{};
    const int n = snprintf(patch, sizeof(patch),
                           "{\"fcd/udp\":{\"token\":\"%s\"}}", escaped);
    if (n <= 0 || (size_t)n >= sizeof(patch) || !cfgStore_->applyJson(patch)) {
        sendJson_(client, "500 Internal Server Error",
                  "{\"ok\":false,\"error\":\"udp_token_save_failed\"}");
        return;
    }
    // A fresh boot requires a new authenticated Hello and cannot leave the
    // previous UDP pairing alive after the credential was changed.
    schedulePortalReboot_(1500U);
    LOGI("Remote Display UDP pairing token updated (configured=%u)",
         token[0] ? 1U : 0U);
    sendJson_(client, "200 OK",
              token[0] ? "{\"ok\":true,\"configured\":true,\"reboot_scheduled\":true}"
                       : "{\"ok\":true,\"configured\":false,\"reboot_scheduled\":true}");
}

void WifiProvisioningModule::sendApStatusJson_(WiFiClient& client)
{
    char ip[24] = {0};
    (void)getApIp_(ip, sizeof(ip));
    char ssid[48] = {0};
    snprintf(ssid, sizeof(ssid), "%s", apSsid_);
    (void)jsonEscape_(ssid, portalEscSsid_, sizeof(portalEscSsid_));

    char out[256] = {0};
    const int n = snprintf(out,
                           sizeof(out),
                           "{\"ok\":true,\"active\":%s,\"mode\":\"%s\",\"ssid\":\"%s\","
                           "\"pass\":\"%s\",\"ip\":\"%s\",\"clients\":%u}",
                           apActive_ ? "true" : "false",
                           apActive_ ? "ap" : "none",
                           portalEscSsid_,
                           apPass_,
                           ip,
                           (unsigned)WiFi.softAPgetStationNum());
    sendJson_(client,
              (n > 0 && (size_t)n < sizeof(out)) ? "200 OK" : "500 Internal Server Error",
              (n > 0 && (size_t)n < sizeof(out))
                  ? out
                  : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.ap\"}}");
}

void WifiProvisioningModule::sendWifiScanJson_(WiFiClient& client)
{
    if (!wifiSvc_ || !wifiSvc_->scanStatusJson) {
        sendJson_(client,
                  "503 Service Unavailable",
                  "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"wifi.scan.get\"}}");
        return;
    }

    portalScanJson_[0] = '\0';
    if (!wifiSvc_->scanStatusJson(wifiSvc_->ctx, portalScanJson_, sizeof(portalScanJson_))) {
        sendJson_(client,
                  "500 Internal Server Error",
                  "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.scan.get\"}}");
        return;
    }
    sendJson_(client, "200 OK", portalScanJson_);
}

void WifiProvisioningModule::sendSaveResponse_(WiFiClient& client, bool ok)
{
    if (ok) {
        sendJson_(client, "200 OK", "{\"ok\":true,\"reboot_scheduled\":true}");
    } else {
        sendJson_(client,
                  "400 Bad Request",
                  "{\"ok\":false,\"err\":{\"code\":\"InvalidData\",\"where\":\"wifi.config.set\"}}");
    }
}

void WifiProvisioningModule::schedulePortalReboot_(uint32_t delayMs)
{
    portalRebootPending_ = true;
    portalRebootAtMs_ = millis() + delayMs;
    LOGI("Provisioning reboot scheduled delay_ms=%lu", (unsigned long)delayMs);
}

bool WifiProvisioningModule::readRequestLine_(WiFiClient& client, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    size_t pos = 0;
    const uint32_t deadline = millis() + 800U;
    while (client.connected() && ((int32_t)(millis() - deadline) < 0)) {
        while (client.available()) {
            const char c = (char)client.read();
            if (c == '\n') {
                out[pos] = '\0';
                return pos > 0U;
            }
            if (c == '\r') {
                continue;
            }
            if (pos < (outLen - 1U)) {
                out[pos++] = c;
            }
        }
        delay(1);
    }
    out[pos] = '\0';
    return pos > 0U;
}

bool WifiProvisioningModule::readHeaderLine_(WiFiClient& client, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    size_t pos = 0;
    const uint32_t deadline = millis() + 800U;
    while (client.connected() && ((int32_t)(millis() - deadline) < 0)) {
        while (client.available()) {
            const char c = (char)client.read();
            if (c == '\n') {
                out[pos] = '\0';
                return true;
            }
            if (c == '\r') {
                continue;
            }
            if (pos < (outLen - 1U)) {
                out[pos++] = c;
            }
        }
        delay(1);
    }
    out[pos] = '\0';
    return pos > 0U;
}

bool WifiProvisioningModule::readRequestBody_(WiFiClient& client, size_t contentLen, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    if (contentLen >= outLen) return false;

    size_t pos = 0;
    const uint32_t deadline = millis() + 1200U;
    while (pos < contentLen && client.connected() && ((int32_t)(millis() - deadline) < 0)) {
        while (client.available() && pos < contentLen) {
            const int raw = client.read();
            if (raw < 0) break;
            out[pos++] = (char)raw;
        }
        if (pos >= contentLen) break;
        delay(1);
    }
    out[pos] = '\0';
    return pos == contentLen;
}

bool WifiProvisioningModule::handleSaveRequest_(const char* query)
{
    if (!cfgStore_ || !query) return false;

    portalSsid_[0] = '\0';
    portalPass_[0] = '\0';
    char enabledStr[8] = {0};
    const bool hasEnabled = getQueryParam_(query, "enabled", enabledStr, sizeof(enabledStr));
    const bool enabled = !hasEnabled ||
                         enabledStr[0] == '1' ||
                         strcasecmp(enabledStr, "true") == 0 ||
                         strcasecmp(enabledStr, "on") == 0 ||
                         strcasecmp(enabledStr, "yes") == 0;
    if (!getQueryParam_(query, "ssid", portalSsid_, sizeof(portalSsid_))) {
        return false;
    }
    (void)getQueryParam_(query, "pass", portalPass_, sizeof(portalPass_));

    if (portalSsid_[0] == '\0') {
        return false;
    }
    if (!jsonEscape_(portalSsid_, portalEscSsid_, sizeof(portalEscSsid_)) ||
        !jsonEscape_(portalPass_, portalEscPass_, sizeof(portalEscPass_))) {
        return false;
    }

    const int n = snprintf(portalJson_,
                           sizeof(portalJson_),
                           "{\"wifi\":{\"enabled\":%s,\"ssid\":\"%s\",\"pass\":\"%s\"}}",
                           enabled ? "true" : "false",
                           portalEscSsid_,
                           portalEscPass_);
    if (n <= 0 || (size_t)n >= sizeof(portalJson_)) {
        return false;
    }

    const bool ok = cfgStore_->applyJson(portalJson_);
    if (ok) {
        refreshWifiConfig_();
        portalCredentialsSaved_ = true;
        (void)notifyWifiConfigChanged_();
        startStaProbe_(millis());
        schedulePortalReboot_(1200U);
        LOGI("Provisioning credentials saved ssid_len=%u pass_len=%u",
             (unsigned)strnlen(portalSsid_, sizeof(portalSsid_)),
             (unsigned)strnlen(portalPass_, sizeof(portalPass_)));
    }
    return ok;
}

bool WifiProvisioningModule::getQueryParam_(const char* query, const char* key, char* out, size_t outLen)
{
    if (!query || !key || !out || outLen == 0U) return false;
    out[0] = '\0';
    const size_t keyLen = strlen(key);
    const char* p = query;
    while (*p != '\0') {
        const char* name = p;
        const char* eq = strchr(name, '=');
        const char* amp = strchr(name, '&');
        if (!amp) {
            amp = name + strlen(name);
        }
        if (eq && eq < amp && (size_t)(eq - name) == keyLen && strncmp(name, key, keyLen) == 0) {
            return urlDecode_(eq + 1, (size_t)(amp - (eq + 1)), out, outLen);
        }
        p = (*amp == '&') ? (amp + 1) : amp;
    }
    return false;
}

bool WifiProvisioningModule::urlDecode_(const char* in, size_t len, char* out, size_t outLen)
{
    if (!in || !out || outLen == 0U) return false;
    size_t o = 0;
    for (size_t i = 0; i < len; ++i) {
        char c = in[i];
        if (c == '+') {
            c = ' ';
        } else if (c == '%' && (i + 2U) < len) {
            const int hi = hexNibble_(in[i + 1U]);
            const int lo = hexNibble_(in[i + 2U]);
            if (hi < 0 || lo < 0) return false;
            c = (char)((hi << 4) | lo);
            i += 2U;
        }
        if (o >= (outLen - 1U)) return false;
        out[o++] = c;
    }
    out[o] = '\0';
    return true;
}

int WifiProvisioningModule::hexNibble_(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool WifiProvisioningModule::jsonEscape_(const char* in, char* out, size_t outLen)
{
    if (!in || !out || outLen == 0U) return false;
    size_t o = 0;
    for (size_t i = 0; in[i] != '\0'; ++i) {
        const unsigned char c = (unsigned char)in[i];
        if (c < 0x20U) {
            continue;
        }
        if (c == '"' || c == '\\') {
            if ((o + 2U) >= outLen) return false;
            out[o++] = '\\';
            out[o++] = (char)c;
        } else {
            if ((o + 1U) >= outLen) return false;
            out[o++] = (char)c;
        }
    }
    out[o] = '\0';
    return true;
}
#endif
