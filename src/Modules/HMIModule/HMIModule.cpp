/**
 * @file HMIModule.cpp
 * @brief Implementation file.
 */

#include "Modules/HMIModule/HMIModule.h"
#include "../../../shared/hmi/NextionPagePolicy.h"
#include "../../../shared/hmi/HmiForceProtocol.h"
#include "Core/Services/IPoolDevice.h"
#include "Core/Services/PoolRefusalJson.h"
#include "Modules/HMIModule/HmiRefusalText.h"

#include "App/BuildFlags.h"
#include "Board/BoardSpec.h"
#include "Board/BoardSerialMap.h"
#include "Core/ConfigStore.h"
#include "Core/EventBus/EventPayloads.h"
#include "Core/AlarmIds.h"
#include "Core/ErrorCodes.h"
#include "Core/Generated/RuntimeUiAlarmText_Generated.h"
#include "Core/Hmi/HmiHomeModeDetails.h"
#include "Core/Hmi/HmiWifiRssi.h"
#include "Core/SystemLimits.h"
#include "Core/Values/DataValueView.h"
#include "Core/Values/InternalAnalogSources.h"
#include "Core/Values/SerialEquipmentValues.h"
#include "Domain/Pool/PoolIds.h"
#include "Domain/Pool/PoolDefaults.h"
#include "Modules/IOModule/IORuntime.h"
#include "Modules/HMIModule/HmiBootTransport.h"
#include "Modules/Network/MQTTModule/MQTTRuntime.h"
#include "Modules/Network/TimeModule/TimeRuntime.h"
#include "Modules/Network/WifiModule/WifiRuntime.h"
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::HMIModule)
#include "Core/ModuleLog.h"
#include "Modules/PoolDeviceModule/PoolDeviceRuntime.h"

namespace {

#ifndef FLOW_HMI_CONFIG_MENU_ENABLED
#define FLOW_HMI_CONFIG_MENU_ENABLED 1
#endif
#ifndef FLOW_TIME_PREFER_INTERNAL_RTC
#define FLOW_TIME_PREFER_INTERNAL_RTC 0
#endif
#ifndef TFT_FIRMW
#define TFT_FIRMW "0.0.0"
#endif
static constexpr bool kConfigMenuEnabled = (FLOW_HMI_CONFIG_MENU_ENABLED != 0);

static bool readSharedAnalogValue_(const DataStore* store, IoId ioId, float& out)
{
    if (!store || ioId < IO_ID_AI_BASE || ioId >= IO_ID_AO_BASE) return false;
    const ValueId valueId = (ValueId)(ValueIds::Analog + (ioId - IO_ID_AI_BASE));
    DataValuePresentation presentation{};
    ValueMetadata metadata{};
    if (!presentDataValueById(store->values, valueId, presentation, metadata, false) ||
        !presentation.available || presentation.wireType != RuntimeUiWireType::Float64) {
        return false;
    }
    out = (float)presentation.f64Value;
    return true;
}

// Read existing DataStore values without caching or silently using stale data.
static bool readAnimNumber_(const DataStore* store, ValueId id,
                            double& out, ValueMetadata& meta)
{
    if (!store || id == VALUE_INVALID) return false;
    DataValuePresentation presentation{};
    if (!presentDataValueById(store->values, id, presentation, meta, false) ||
        !presentation.available || presentation.wireType != RuntimeUiWireType::Float64 ||
        !isfinite(presentation.f64Value)) return false;
    out = presentation.f64Value;
    return true;
}

static bool animFlowToM3h_(double raw, const char* unit, double& converted)
{
    if (!unit || !isfinite(raw) || raw < 0.0) return false;
    if (strcmp(unit, "m3/h") == 0) converted = raw;
    else if (strcmp(unit, "l/h") == 0) converted = raw / 1000.0;
    else if (strcmp(unit, "m3/min") == 0) converted = raw * 60.0;
    else if (strcmp(unit, "l/min") == 0) converted = raw * 0.06;
    else return false;
    return isfinite(converted);
}
static constexpr const char* kHmiModulePrefix = "hmi/";
static constexpr const char* kPoolLogicSensorsModule = "poollogic/sensors";
static constexpr const char* kPoolLogicDeviceModule = "poollogic/devices";
static constexpr const char* kPoolLogicModesModule = "poollogic/modes";
static constexpr const char* kPoolLogicPhModule = "poollogic/ph";
static constexpr const char* kPoolLogicChlorineModule = "poollogic/chlorine";
static constexpr const char* kPoolLogicHeaterModule = "poollogic/heater";
static constexpr size_t kPoolLogicSensorsJsonBufSize = 480U;
static constexpr size_t kPoolLogicDeviceJsonBufSize = 192U;
static constexpr size_t kPoolLogicModeJsonBufSize = 256U;
static constexpr uint8_t kLedBitWifiConnected = 0;
static constexpr uint8_t kLedBitPageSelect = 1;
static constexpr uint8_t kLedBitModeA = 2;
static constexpr uint8_t kLedBitModeB = 3;
// Faceplate wiring: LED1..LED4=P0..P3, then LED5..LED8=P7..P4.
static constexpr uint8_t kLedBitAlarmA = 7;
static constexpr uint8_t kLedBitAlarmB = 6;
static constexpr uint8_t kLedBitAlarmC = 5;
static constexpr uint8_t kLedBitAlarmD = 4;
static constexpr uint32_t kLedPageTogglePeriodMs = 2000U;
static constexpr uint8_t kInvalidRuntimeIndex = 0xFFU;
static constexpr uint32_t kHomePublishWaterTemp = 1UL << 0;
static constexpr uint32_t kHomePublishAirTemp = 1UL << 1;
static constexpr uint32_t kHomePublishPh = 1UL << 2;
static constexpr uint32_t kHomePublishOrp = 1UL << 3;
static constexpr uint32_t kHomePublishPhGauge = 1UL << 4;
static constexpr uint32_t kHomePublishOrpGauge = 1UL << 5;
static constexpr uint32_t kHomePublishStateBits = 1UL << 6;
static constexpr uint32_t kHomePublishTime = 1UL << 7;
static constexpr uint32_t kHomePublishDate = 1UL << 8;
static constexpr uint32_t kHomePublishAlarmBits = 1UL << 9;
static constexpr uint32_t kHomePublishErrorMessage = 1UL << 10;
static constexpr uint32_t kHomePublishPsi = 1UL << 11;
// Opt-in Anim text fields: pressure reuses bit 11; seven extras use 12..18.
static constexpr uint32_t kHomePublishAnimFields = 0x1FFUL << 11; // 9 fields, IDs 9..17
static constexpr uint32_t kHomePublishAll = kHomePublishWaterTemp |
                                            kHomePublishAirTemp |
                                            kHomePublishPh |
                                            kHomePublishOrp |
                                            kHomePublishPhGauge |
                                            kHomePublishOrpGauge |
                                            kHomePublishStateBits |
                                            kHomePublishTime |
                                            kHomePublishDate |
                                            kHomePublishAlarmBits |
                                            kHomePublishErrorMessage |
                                            kHomePublishAnimFields;
static constexpr uint32_t kClockPublishCheckMs = 1000U;
// Bits 16..18 encode local Flow.io Wi-Fi RSSI; RemoteDisplay substitutes its
// own station RSSI at the UART boundary while preserving all other bits.
static constexpr uint32_t kHomePeriodicRefreshPeriodMs = 10000U;
static constexpr uint32_t kNextionPageProbeInitialPeriodMs = 1000U;
static constexpr uint8_t kNextionPageProbeInitialAttempts = 10U;
static constexpr uint32_t kNextionPageProbeSteadyPeriodMs = 30000U;
static constexpr uint32_t kNextionMotionWakeRetryMs = 1000U;
static constexpr uint32_t kDisplayVersionProbePeriodMs = 60000U;
static constexpr uint32_t kInvalidClockStamp = 0xFFFFFFFFUL;
static constexpr uint32_t kRtcFallbackDelayMs = 30000U;
static constexpr uint32_t kRtcFallbackRetryMs = 10000U;
static constexpr uint32_t kRtcPushRetryMs = 60000U;
static constexpr uint16_t kLocalNextionRtcReadTimeoutMs = 180U;
static constexpr uint16_t kRemoteNextionRtcReadTimeoutMs = 200U;
static constexpr const char* kNextionDisplayVersionExpected = TFT_FIRMW;
static constexpr const char* kNextionLegacyV2DisplayVersion = "2.0.0";
// Nextion 5/7-inch screens and remote-display installations may still run 6.0.0.
static constexpr const char* kNextionLegacyV6DisplayVersion = "6.0.0";
static constexpr uint8_t kNextionHomePagePrimary = 0U;
static constexpr uint8_t kNextionHomePageAlias = 1U;
static constexpr uint8_t kNextionConfigPagePrimary = 10U;
static constexpr uint8_t kNextionConfigPageAlias = 2U;
static constexpr uint8_t kNextionAlarmPagePrimary = 11U;
static constexpr uint8_t kNextionAlarmPageAlias = 3U;
static constexpr const char* kNextionDegreeC = "\xC2\xB0""C";
static constexpr bool kFrontLedsSupported = true;
static constexpr bool kWs2812StatusLedDefaultEnabled =
    true;
static constexpr int8_t kWs2812StatusLedGpio = 38;
static constexpr uint8_t kWs2812T0BlueRed = 0U;
static constexpr uint8_t kWs2812T0BlueGreen = 0U;
static constexpr uint8_t kWs2812T0BlueBlue = 255U;
static constexpr uint8_t kWs2812T0BlueBrightness = 128U;
static constexpr uint8_t kWs2812AlarmRedRed = 255U;
static constexpr uint8_t kWs2812AlarmRedGreen = 0U;
static constexpr uint8_t kWs2812AlarmRedBlue = 0U;
static constexpr uint8_t kWs2812AlarmRedBrightness = 128U;
static constexpr uint8_t kWs2812ProvisioningRed = 255U;
static constexpr uint8_t kWs2812ProvisioningGreen = 96U;
static constexpr uint8_t kWs2812ProvisioningBlue = 0U;
static constexpr uint8_t kWs2812ProvisioningBrightness = 160U;
static constexpr uint16_t kWs2812NetSlowBlinkOnMs = 750U;
static constexpr uint16_t kWs2812NetSlowBlinkOffMs = 750U;
static constexpr uint16_t kWs2812NetFastBlinkOnMs = 150U;
static constexpr uint16_t kWs2812NetFastBlinkOffMs = 150U;
static constexpr uint16_t kWs2812NormalBreathePeriodMs = 900U;
static constexpr uint16_t kWs2812ProvisioningBreathePeriodMs = 700U;
static constexpr uint32_t kWs2812AlarmAlternationMs = 2000U;
static constexpr uint32_t kHmiLedDebugPeriodMs = 5000U;

static bool isSupportedNextionDisplayVersion_(const char* version)
{
    return version &&
           (strcmp(version, kNextionDisplayVersionExpected) == 0 ||
            strcmp(version, kNextionLegacyV6DisplayVersion) == 0 ||
            strcmp(version, kNextionLegacyV2DisplayVersion) == 0);
}

static const char* const kMonthNamesFr[] = {
    "Janvier",
    "Février",
    "Mars",
    "Avril",
    "Mai",
    "Juin",
    "Juillet",
    "Août",
    "Septembre",
    "Octobre",
    "Novembre",
    "Décembre",
};

static const char* const kDayNamesFr[] = {
    "Dimanche",
    "Lundi",
    "Mardi",
    "Mercredi",
    "Jeudi",
    "Vendredi",
    "Samedi",
};

static uint16_t gaugePercentFromSetpoint_(float value, float setpoint)
{
    const float span = fabsf(setpoint) * 0.30f;
    if (span <= 0.0001f) return 140U;

    const float low = setpoint - span;
    const float high = setpoint + span;
    const float normalized = ((value - low) / (high - low)) * 280.0f;
    if (normalized <= 0.0f) return 0U;
    if (normalized >= 280.0f) return 280U;
    return (uint16_t)lroundf(normalized);
}

// The new 3.5in Home atlas uses fixed physical pH / ORP ranges and real
// safety thresholds. The only shipped V7 3.5in TFT uses this scale; legacy
// V2/V6 5in and 7in screens keep their historical setpoint-relative scale.
// Both local UART and remote UDP already convey the display version.
static uint16_t gaugePercentForNextion35V7_(float value, HmiHomeGaugeField field)
{
    const float minimum = field == HmiHomeGaugeField::PhPercent ? 6.0f : 550.0f;
    const float maximum = field == HmiHomeGaugeField::PhPercent ? 8.5f : 850.0f;
    if (!isfinite(value)) return 140U;
    const float percent = ((value - minimum) / (maximum - minimum)) * 280.0f;
    if (percent <= 0.0f) return 0U;
    if (percent >= 280.0f) return 280U;
    return (uint16_t)lroundf(percent);
}

// The dual 800x480 Anim dials have different physical endpoints from the
// 3.5in V7 HMI. Send the SAME 0..280 Nextion needle domain, but scale
// to the actual graduations painted on pageHomeAnim: pH 6.5..8.5,
// ORP 600..800 mV. Do not modify the original 3.5in or legacy behavior.
static uint16_t gaugePercentForNextionAnim800_(float value, HmiHomeGaugeField field)
{
    const float minimum = field == HmiHomeGaugeField::PhPercent ? 6.5f : 600.0f;
    const float maximum = field == HmiHomeGaugeField::PhPercent ? 8.5f : 800.0f;
    if (!isfinite(value)) return 140U;
    const float normalized = ((value - minimum) / (maximum - minimum)) * 280.0f;
    if (normalized <= 0.0f) return 0U;
    if (normalized >= 280.0f) return 280U;
    return (uint16_t)lroundf(normalized);
}

static inline uint8_t normalizeLedPage_(uint8_t page)
{
    return (page == 2U) ? 2U : 1U;
}

static bool isHomePageCode_(uint8_t pageId)
{
    return pageId == 0U || pageId == 1U;
}

static const char* hmiEventTypeName_(HmiEventType type)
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
        default: return "Unknown";
    }
}

static bool isAlarmPageCode_(uint8_t pageId)
{
    return pageId == kNextionAlarmPagePrimary || pageId == kNextionAlarmPageAlias;
}

static bool isConfigPageCode_(uint8_t pageId)
{
    return pageId == kNextionConfigPagePrimary || pageId == kNextionConfigPageAlias;
}

static uint32_t alarmMaskFromId_(AlarmId id)
{
    switch (id) {
        case AlarmId::PoolPsiLow: return 1UL;
        case AlarmId::PoolPsiHigh: return 2UL;
        case AlarmId::PoolPhTankLow: return 4UL;
        case AlarmId::PoolChlorineTankLow: return 8UL;
        case AlarmId::PoolPhPumpMaxUptime: return 16UL;
        case AlarmId::PoolChlorinePumpMaxUptime: return 32UL;
        case AlarmId::PoolWaterLevelLow: return 64UL;
        default: return 0UL;
    }
}

static bool isRtcDateTimeValid_(const HmiRtcDateTime& rtc)
{
    return rtc.year >= 2021U &&
           rtc.year <= 2099U &&
           rtc.month >= 1U &&
           rtc.month <= 12U &&
           rtc.day >= 1U &&
           rtc.day <= 31U &&
           rtc.hour <= 23U &&
           rtc.minute <= 59U &&
           rtc.second <= 59U;
}

static bool rtcDateTimeToEpoch_(const HmiRtcDateTime& rtc, uint64_t& epoch)
{
    epoch = 0ULL;
    if (!isRtcDateTimeValid_(rtc)) return false;

    struct tm local{};
    local.tm_year = (int)rtc.year - 1900;
    local.tm_mon = (int)rtc.month - 1;
    local.tm_mday = (int)rtc.day;
    local.tm_hour = (int)rtc.hour;
    local.tm_min = (int)rtc.minute;
    local.tm_sec = (int)rtc.second;
    local.tm_isdst = -1;

    const time_t converted = mktime(&local);
    if (converted < (time_t)1609459200) return false;
    if ((uint16_t)(local.tm_year + 1900) != rtc.year ||
        (uint8_t)(local.tm_mon + 1) != rtc.month ||
        (uint8_t)local.tm_mday != rtc.day ||
        (uint8_t)local.tm_hour != rtc.hour ||
        (uint8_t)local.tm_min != rtc.minute) {
        return false;
    }

    epoch = (uint64_t)converted;
    return true;
}

static bool epochToRtcDateTime_(uint64_t epoch, HmiRtcDateTime& out)
{
    out = HmiRtcDateTime{};
    const time_t t = (time_t)epoch;
    struct tm local{};
    if (!localtime_r(&t, &local)) return false;
    out.year = (uint16_t)(local.tm_year + 1900);
    out.month = (uint8_t)(local.tm_mon + 1);
    out.day = (uint8_t)local.tm_mday;
    out.hour = (uint8_t)local.tm_hour;
    out.minute = (uint8_t)local.tm_min;
    out.second = (uint8_t)local.tm_sec;
    return isRtcDateTimeValid_(out);
}

static uint32_t rtcDayStamp_(uint64_t epoch)
{
    const time_t t = (time_t)epoch;
    struct tm local{};
    if (!localtime_r(&t, &local)) return kInvalidClockStamp;
    return ((uint32_t)(local.tm_year + 1900) * 1000UL) + (uint32_t)local.tm_yday;
}

static bool findJsonBool_(const char* json, const char* key, bool& out)
{
    if (!json || !key || key[0] == '\0') return false;
    char needle[48]{};
    const int nn = snprintf(needle, sizeof(needle), "\"%s\":", key);
    if (nn <= 0 || (size_t)nn >= sizeof(needle)) return false;
    const char* p = strstr(json, needle);
    if (!p) return false;
    p += nn;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    if (strncmp(p, "true", 4) == 0) {
        out = true;
        return true;
    }
    if (strncmp(p, "false", 5) == 0) {
        out = false;
        return true;
    }
    return false;
}

static bool hasValidNetworkIp_(const IpV4& ip)
{
    return ip.b[0] != 0U || ip.b[1] != 0U || ip.b[2] != 0U || ip.b[3] != 0U;
}

static bool isNetworkConnected_(const DataStoreService* dsSvc)
{
    if (!dsSvc || !dsSvc->store) return false;
    const DataStore& ds = *dsSvc->store;
    if (!networkReady(ds)) return false;
    return hasValidNetworkIp_(networkIp(ds));
}

static bool formatSensorIoRef_(IoId ioId, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';

    if (ioId == IO_ID_INVALID) {
        snprintf(out, outLen, "none");
        return false;
    }

    if (ioId >= IO_ID_AI_BASE && ioId < (IoId)(IO_ID_AI_BASE + Limits::Io::MaxAnalogEndpoints)) {
        snprintf(out, outLen, "a%02u", (unsigned)(ioId - IO_ID_AI_BASE));
        return true;
    }

    if (ioId >= IO_ID_DI_BASE && ioId < (IoId)(IO_ID_DI_BASE + Limits::Io::MaxDigitalInputs)) {
        snprintf(out, outLen, "i%02u", (unsigned)(ioId - IO_ID_DI_BASE));
        return true;
    }

    snprintf(out, outLen, "unknown");
    return false;
}

static bool findJsonUInt16_(const char* json, const char* key, uint16_t& out)
{
    if (!json || !key || key[0] == '\0') return false;
    char needle[48]{};
    const int nn = snprintf(needle, sizeof(needle), "\"%s\":", key);
    if (nn <= 0 || (size_t)nn >= sizeof(needle)) return false;
    const char* p = strstr(json, needle);
    if (!p) return false;
    p += nn;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;
    if (*p < '0' || *p > '9') return false;

    unsigned long v = 0UL;
    while (*p >= '0' && *p <= '9') {
        v = (v * 10UL) + (unsigned long)(*p - '0');
        if (v > 65535UL) return false;
        ++p;
    }
    out = (uint16_t)v;
    return true;
}

static bool findJsonFloat_(const char* json, const char* key, float& out)
{
    if (!json || !key || key[0] == '\0') return false;
    char needle[48]{};
    const int nn = snprintf(needle, sizeof(needle), "\"%s\":", key);
    if (nn <= 0 || (size_t)nn >= sizeof(needle)) return false;
    const char* p = strstr(json, needle);
    if (!p) return false;
    p += nn;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') ++p;

    char* end = nullptr;
    const float value = strtof(p, &end);
    if (end == p) return false;
    out = value;
    return true;
}

static bool extractJsonStringField_(const char* json, const char* key, char* out, size_t outLen)
{
    if (!out || outLen == 0) return false;
    out[0] = '\0';
    if (!json || !key || key[0] == '\0') return false;

    char needle[48]{};
    const int nn = snprintf(needle, sizeof(needle), "\"%s\":\"", key);
    if (nn <= 0 || (size_t)nn >= sizeof(needle)) return false;
    const char* p = strstr(json, needle);
    if (!p) return false;
    p += nn;

    size_t pos = 0;
    while (*p != '\0' && *p != '"' && pos + 1 < outLen) {
        const unsigned char uc = (unsigned char)*p;
        if (uc < 32U) break;
        out[pos++] = (char)uc;
        ++p;
    }
    out[pos] = '\0';
    return pos > 0;
}

#if FLOW_HMI_CONFIG_MENU_ENABLED
static const ConfigMenuHint kHints[] = {
    {"hmi/nextion", "transport", {ConfigMenuWidget::Select, true, 0.0f, 0.0f, 1.0f, "local|remote|none"}},
    {"poollogic/filtration", "filtr_start_min", {ConfigMenuWidget::Slider, true, 0.0f, 23.0f, 1.0f, nullptr}},
    {"poollogic/filtration", "filtr_stop_max", {ConfigMenuWidget::Slider, true, 0.0f, 23.0f, 1.0f, nullptr}},
    {"poollogic/ph", "ph_setpoint", {ConfigMenuWidget::Slider, true, 6.6f, 7.8f, 0.1f, nullptr}},
    {"poollogic/chlorine", "dis_setpoint", {ConfigMenuWidget::Slider, true, 450.0f, 950.0f, 10.0f, nullptr}},
    {"time", "tz", {ConfigMenuWidget::Select, true, 0.0f, 0.0f, 1.0f,
                    "CET-1CEST,M3.5.0/2,M10.5.0/3|UTC0|EST5EDT,M3.2.0/2,M11.1.0/2"}}
};
#endif

} // namespace

void HMIModule::applyOutputConfig_()
{
    // Transport is selected once at boot, never by old NVS switches or by
    // a transient UDP disconnect. Legacy enabled keys are ignored.
    if (displayDisabledByVersion_ && driver_) {
        LOGW("HMI display deactivated: unsupported or undetected Nextion version");
        driver_ = nullptr;
        driverReady_ = false;
        configMenuActive_ = false;
        alarmPageActive_ = false;
    }

    TfaVeniceRf433Config veniceCfg{};
    veniceCfg.enabled = cfgData_.veniceEnabled;
    veniceCfg.txPin =
        (cfgData_.veniceTxGpio >= 0 && cfgData_.veniceTxGpio <= 127) ? (int8_t)cfgData_.veniceTxGpio : (int8_t)-1;
    venice_.setConfig(veniceCfg);

    (void)ws2812StatusLed_.setEnabled(cfgData_.waveshareLedEnabled);
    ledMaskValid_ = false;
}

void HMIModule::selectBootTransport_()
{
    if (bootTransportSelected_) return;
    bootTransportSelected_ = true;

    // Explicit preference is latched once. Only the selected transport may
    // initialize hardware. Legacy NVS enable flags are ignored.
    bootTransport_ = selectHmiBootTransport(cfgData_.nextionTransport);
    const HmiBootTransport choice = bootTransport_;
    const bool uartConfigured =
        Board::SerialMap::hmiRxPin() >= 0 && Board::SerialMap::hmiTxPin() >= 0;
    const bool uartBlocked = Board::SerialMap::hmiUartBlockedByNativeUsb();
    const bool uartUsable = uartConfigured && !uartBlocked;
    if (choice == HmiBootTransport::LocalUart && uartUsable) {
        // NextionDriver::begin() already probes the physical identity and
        // HMI version using bounded UART response timeouts.
        nextion_.setPreferredHomeAnim(strcmp(cfgData_.nextionHomeSkin, "anim") == 0);
        if (nextion_.begin()) {
            // A Nextion may boot asleep or still be loading its HMI.
            // Reprobe any identity or version that is still missing, once.
            if (!nextion_.hasDisplayIdentity() || !nextion_.hasDisplayVersion()) {
                (void)nextion_.wakeFromSleep();
                if (!nextion_.hasDisplayIdentity()) {
                    (void)nextion_.detectDisplayIdentity(350U, true);
                }
                if (!nextion_.hasDisplayVersion()) {
                    (void)nextion_.detectDisplayVersion(300U, true);
                }
            }
            if (nextion_.hasDisplayIdentity() && !nextion_.hasDisplayVersion()) {
                // A physical Nextion may still be on the noninteractive OTA
                // globals page. A single missed UART version reply must not
                // permanently disable the HMI after an ESP32-only reboot.
                for (uint8_t attempt = 0U;
                     attempt < 3U && !nextion_.hasDisplayVersion(); ++attempt) {
                    (void)nextion_.wakeFromSleep();
                    (void)nextion_.requestHomePage();
                    vTaskDelay(pdMS_TO_TICKS(120));
                    (void)nextion_.detectDisplayVersion(450U, true);
                }
            }
        }
    }

    switch (choice) {
        case HmiBootTransport::LocalUart:
            if (uartUsable) {
                driver_ = static_cast<IHmiDriver*>(&nextion_);
                LOGI("HMI boot transport: local UART selected; RemoteDisplay inactive");
            } else {
                driver_ = nullptr;
                LOGW("HMI boot transport: local UART selected but pins unavailable or blocked by native USB; no fallback");
            }
            break;
        case HmiBootTransport::RemoteUdp:
            driver_ = static_cast<IHmiDriver*>(&remoteUdp_);
            LOGI("HMI boot transport: remote UDP selected (waiting for pairing)");
            break;
        case HmiBootTransport::Disabled:
        default:
            driver_ = nullptr;
            LOGI("HMI boot transport: none selected");
            break;
    }

    // The persisted choice is independent of the latched runtime transport.
    // Never advertise a pending ConfigStore edit as the active transport.
    driverReady_ = false;
    // The HMI 7.0.0 emits HomeSyncRequest from its actual pageHome.load;
    // UART TX success alone does not prove that the black OTA page exited.
    nextionHomeRecovery_.reset();
    if (choice == HmiBootTransport::LocalUart &&
        nextion_.hasDisplayVersion() &&
        strcmp(nextion_.displayVersion(), "7.0.0") == 0) {
        nextionHomeRecovery_.start(NextionHomeRecovery::Reason::Boot, millis());
    }
    nextionVersionDetected_ = false;
    nextionVersion_[0] = '\0';
    homePageVisible_ = false;
    observedDisplayPage_ = 0xFFU;
    forceSelectedRole_ = forceSelectedSlot_ = 0xFFU;
    forceReply_[0] = 0;
    menuPageVisible_ = false;
    menuSessionActive_ = false;
    configMenuActive_ = false;
    alarmPageActive_ = false;
    viewDirty_ = true;
    queueHomePublish_(kHomePublishAll);
}

void HMIModule::setRemoteUdpServer(HmiUdpServerModule* server)
{
    remoteUdpServer_ = server;
    remoteUdp_.setUdpServer(server);
}

bool HMIModule::requestRefresh_()
{
    if (configMenuActive_ || alarmPageActive_) viewDirty_ = true;
    return true;
}

bool HMIModule::openConfigHome_()
{
#if FLOW_HMI_CONFIG_MENU_ENABLED
    if (!ensureConfigMenuReady_()) return false;
    const bool ok = menu_.home();
    if (ok) {
        configMenuActive_ = true;
        viewDirty_ = true;
    }
    return ok;
#else
    return false;
#endif
}

bool HMIModule::openConfigModule_(const char* module)
{
#if FLOW_HMI_CONFIG_MENU_ENABLED
    if (!ensureConfigMenuReady_()) return false;
    const bool ok = menu_.openModule(module);
    if (ok) {
        configMenuActive_ = true;
        viewDirty_ = true;
    }
    return ok;
#else
    (void)module;
    return false;
#endif
}

bool HMIModule::setLedPage_(uint8_t page)
{
    const uint8_t newPage = normalizeLedPage_(page);
    if (ledPage_ != newPage) {
        ledPage_ = newPage;
        applyLedMask_(true);
    }
    return true;
}

uint8_t HMIModule::getLedPage_() const
{
    return ledPage_;
}

bool HMIModule::setStatusLedState_(const HmiStatusLedState* state)
{
    if (!state) return false;

    Ws2812StatusLedState next{};
    next.enabled = state->enabled;
    next.blinkEnabled = state->blinkEnabled;
    next.red = state->red;
    next.green = state->green;
    next.blue = state->blue;
    next.brightness = state->brightness;
    next.blinkOnMs = state->blinkOnMs;
    next.blinkOffMs = state->blinkOffMs;
    next.breatheEnabled = false;
    ws2812AutoWifiMode_ = false;
    ws2812AutoWifiApplied_ = false;
    return ws2812StatusLed_.setState(next);
}

bool HMIModule::getStatusLedState_(HmiStatusLedState* out) const
{
    if (!out) return false;
    Ws2812StatusLedState current{};
    if (!ws2812StatusLed_.getState(current)) return false;
    out->enabled = current.enabled;
    out->blinkEnabled = current.blinkEnabled || current.breatheEnabled;
    out->red = current.red;
    out->green = current.green;
    out->blue = current.blue;
    out->brightness = current.brightness;
    out->blinkOnMs = current.blinkOnMs;
    out->blinkOffMs = current.blinkOffMs;
    return true;
}

bool HMIModule::setStatusLedAutoWifiMode_(bool enabled)
{
    ws2812AutoWifiMode_ = enabled;
    ws2812AutoWifiApplied_ = false;
    ws2812AutoWifiAlarmRedPhaseLast_ = false;
    return true;
}

bool HMIModule::isStatusLedAutoWifiMode_() const
{
    return ws2812AutoWifiMode_;
}

bool HMIModule::setLedCondition_(HmiLedCondition condition, bool active)
{
    ws2812AutoWifiMode_ = true;
    ws2812StatusLed_.setCondition(condition, active);
    return true;
}

void HMIModule::clearLedConditions_()
{
    ws2812StatusLed_.clearAllConditions();
}

void HMIModule::setBootComplete_()
{
    ws2812StatusLed_.setBootComplete();
}

bool HMIModule::setLedEnabled_(bool enabled)
{
    return ws2812StatusLed_.setEnabled(enabled);
}

bool HMIModule::setLedBrightness_(uint8_t brightness)
{
    return ws2812StatusLed_.setBrightness(brightness);
}

bool HMIModule::getDisplayVersion_(char* out, size_t outLen) const
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    // The local Nextion version is cached after its UART handshake. The remote
    // version must not remain advertised after the authenticated UDP peer is
    // disconnected; it will be reported again when that peer reconnects.
    if (!nextionVersionDetected_ || !driver_) return false;
    if (driver_ == static_cast<const IHmiDriver*>(&remoteUdp_) &&
        (!remoteUdpServer_ || !remoteUdpServer_->isDisplayOnline())) return false;
    strncpy(out, nextionVersion_, outLen - 1U);
    out[outLen - 1U] = '\0';
    return true;
}

bool HMIModule::getLocalDisplayIdentity_(HmiDisplayIdentity* out) const
{
    if (!out || driver_ != static_cast<const IHmiDriver*>(&nextion_) ||
        !nextion_.hasDisplayIdentity()) return false;
    *out = nextion_.displayIdentity();
    if (nextion_.hasDisplayVersion()) {
        strncpy(out->applicationVersion, nextion_.displayVersion(), sizeof(out->applicationVersion) - 1U);
        out->applicationVersion[sizeof(out->applicationVersion) - 1U] = '\0';
    }
    return true;
}

bool HMIModule::setFirmwareUpdateScreen_(bool active)
{
    // Called by the Flash worker, never write directly to the HMI UART from
    // this callback: the HMI module task is the sole local Nextion owner.
    portENTER_CRITICAL(&localDisplayUpdateMux_);
    firmwareUpdateScreenRequested_ = active;
    portEXIT_CRITICAL(&localDisplayUpdateMux_);
    return true;
}

bool HMIModule::setLocalDisplayUpdateMode_(bool enabled, uint16_t timeoutMs)
{
    // Explicit recovery is still allowed in local mode even when the TFT
    // version was unreadable. It must never take UART ownership in none/remote.
    if (enabled && (!bootTransportSelected_ || bootTransport_ != HmiBootTransport::LocalUart ||
                    Board::SerialMap::hmiRxPin() < 0 || Board::SerialMap::hmiTxPin() < 0 ||
                    Board::SerialMap::hmiUartBlockedByNativeUsb())) return false;
    portENTER_CRITICAL(&localDisplayUpdateMux_);
    localDisplayUpdateRequested_ = enabled;
    portEXIT_CRITICAL(&localDisplayUpdateMux_);

    const uint32_t start = millis();
    do {
        bool active = false;
        portENTER_CRITICAL(&localDisplayUpdateMux_);
        active = localDisplayUpdateActive_;
        portEXIT_CRITICAL(&localDisplayUpdateMux_);
        if (active == enabled) return true;
        vTaskDelay(pdMS_TO_TICKS(5));
    } while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs);

    // A timed-out suspend request must not leave the HMI task configured to
    // release its UART after the firmware-update worker has already aborted.
    if (enabled) {
        portENTER_CRITICAL(&localDisplayUpdateMux_);
        localDisplayUpdateRequested_ = false;
        portEXIT_CRITICAL(&localDisplayUpdateMux_);
    }
    return false;
}

void HMIModule::synchronizeLocalDisplayUpdateMode_()
{
    bool requested = false;
    bool active = false;
    portENTER_CRITICAL(&localDisplayUpdateMux_);
    requested = localDisplayUpdateRequested_;
    active = localDisplayUpdateActive_;
    portEXIT_CRITICAL(&localDisplayUpdateMux_);
    if (requested == active) return;

    if (requested) {
        nextion_.end();
        driverReady_ = false;
    }

    portENTER_CRITICAL(&localDisplayUpdateMux_);
    localDisplayUpdateActive_ = requested;
    portEXIT_CRITICAL(&localDisplayUpdateMux_);
}

HMIModule::HMIModule(const BoardSpec& board)
{
    const I2cBusSpec* ioBus = boardFindI2cBus(board, "io");
    if (ioBus) {
        frontLedI2cSda_ = ioBus->sdaPin;
        frontLedI2cScl_ = ioBus->sclPin;
        frontLedI2cFrequencyHz_ = ioBus->frequencyHz;
    }
    const IoPointSpec* tx433 = boardFindIoPoint(board, BoardSignal::Tx433);
    if (tx433) {
        cfgData_.veniceTxGpio = tx433->pin;
    }
}

void HMIModule::init(ConfigStore& cfg, ServiceRegistry& services)
{
    services_ = &services;
    portENTER_CRITICAL(&localDisplayUpdateMux_);
    localDisplayUpdateRequested_ = false;
    localDisplayUpdateActive_ = false;
    firmwareUpdateScreenRequested_ = false;
    portEXIT_CRITICAL(&localDisplayUpdateMux_);
    firmwareUpdateScreenDrawn_ = false;
    firmwareUpdateScreenDrawAttemptMs_ = 0U;
    firmwareUpdateScreenWakeMs_ = 0U;
    nextionHomeRecovery_.reset();
    hmiSvc_.setFirmwareUpdateScreen =
        ServiceBinding::bind<&HMIModule::setFirmwareUpdateScreen_>;
    hmiSvc_.getRemoteDisplayBootGeneration =
        ServiceBinding::bind<&HMIModule::getRemoteDisplayBootGeneration_>;
    cfg.registerVar(ledsEnabledVar_);
    cfg.registerVar(waveshareLedEnabledVar_);
    transportVar_.validateText = [](const char* value) {
        return value && isHmiTransportValid(value);
    };
    cfg.registerVar(transportVar_);
    nextionHomeSkinVar_.validateText = [](const char* value) {
        return value && (strcmp(value, "origin") == 0 || strcmp(value, "anim") == 0);
    };
    cfg.registerVar(nextionHomeSkinVar_);
    cfg.registerVar(nextionSleepTimeoutVar_);
    cfg.registerValidator([](void* context, const ConfigCandidate& candidate) {
        auto* self = static_cast<HMIModule*>(context);
        if (!candidate.contains(self->nextionSleepTimeoutVar_)) return true;
        uint16_t seconds = 0U;
        return candidate.read(self->nextionSleepTimeoutVar_, self->cfgData_.nextionSleepTimeout, seconds)
            && (seconds == 0U || seconds >= 3U);
    }, this);
    cfg.registerVar(nextionMotionIoIdVar_);
    cfg.registerVar(veniceEnabledVar_);
    cfg.registerVar(veniceTxGpioVar_);

    logHub_ = services.get<LogHubService>(ServiceId::LogHub);
    cfgSvc_ = services.get<ConfigStoreService>(ServiceId::ConfigStore);
    dsSvc_ = services.get<DataStoreService>(ServiceId::DataStore);
    alarmSvc_ = services.get<AlarmService>(ServiceId::Alarm);
    ioSvc_ = services.get<IOServiceV2>(ServiceId::Io);
    domainStatusSvc_ = services.get<DomainStatusService>(ServiceId::DomainStatus);
    cmdSvc_ = services.get<CommandService>(ServiceId::Command);
    timeSvc_ = services.get<TimeService>(ServiceId::Time);
    wifiSvc_ = services.get<WifiService>(ServiceId::Wifi);
    localeSvc_ = services.get<LocaleService>(ServiceId::Locale);
    const I2cBusService* i2cBusSvc = services.get<I2cBusService>(ServiceId::I2cBus);
    i2cBus_ = i2cBusSvc ? i2cBusSvc->bus : nullptr;
    netAccessSvc_ = services.get<NetworkAccessService>(ServiceId::NetworkAccess);
    auto* ebSvc = services.get<EventBusService>(ServiceId::EventBus);
    eventBus_ = ebSvc ? ebSvc->bus : nullptr;

    if (!cfgSvc_) {
        LOGE("Config service unavailable");
        return;
    }

#if FLOW_HMI_CONFIG_MENU_ENABLED
    {
        LOGI("Config menu enabled (lazy init)");
    }
#else
    {
        LOGI("Config menu disabled at compile-time");
    }
#endif

    if (eventBus_) {
        eventBus_->subscribe(EventId::ConfigChanged, &HMIModule::onEventStatic_, this);
        eventBus_->subscribe(EventId::DataChanged, &HMIModule::onEventStatic_, this);
        eventBus_->subscribe(EventId::AlarmRaised, &HMIModule::onEventStatic_, this);
        eventBus_->subscribe(EventId::AlarmCleared, &HMIModule::onEventStatic_, this);
    }

    if (!services.add(ServiceId::Hmi, &hmiSvc_)) {
        LOGE("service registration failed: %s", toString(ServiceId::Hmi));
    }

    NextionDriverConfig dcfg{};
    dcfg.serial = &Board::SerialMap::hmiSerial();
    dcfg.rxPin = Board::SerialMap::hmiRxPin();
    dcfg.txPin = Board::SerialMap::hmiTxPin();
    dcfg.baud = Board::SerialMap::hmiBaud();
    dcfg.homePageId = kNextionHomePagePrimary;
    dcfg.homePageAliasId = kNextionHomePageAlias;
    dcfg.configPageId = kNextionConfigPagePrimary;
    dcfg.configPageAliasId = kNextionConfigPageAlias;
    dcfg.alarmPageId = kNextionAlarmPagePrimary;
    dcfg.alarmPageAliasId = kNextionAlarmPageAlias;
    nextion_.setConfig(dcfg);
    bootTransportSelected_ = false;
    bootTransport_ = HmiBootTransport::Disabled;
    applyOutputConfig_();
    Ws2812StatusLedDriver::Config wsCfg{};
    wsCfg.enabled = kWs2812StatusLedDefaultEnabled;
    wsCfg.gpio = kWs2812StatusLedGpio;
    ws2812StatusLed_.setConfig(wsCfg);
    const bool ws2812Ready = ws2812StatusLed_.begin();
    (void)ws2812StatusLed_.setEnabled(cfgData_.waveshareLedEnabled);
    driverReady_ = false;
    displayDisabledByVersion_ = false;
    homePageVisible_ = false;
    observedDisplayPage_ = 0xFFU;
    forceSelectedRole_ = forceSelectedSlot_ = 0xFFU;
    forceReply_[0] = 0;
    menuSessionActive_ = false;
    menuPageVisible_ = false;
    alarmPageActive_ = false;
    configMenuReady_ = false;
    configMenuActive_ = false;
    viewDirty_ = true;
    lastRenderMs_ = 0;
    lastHmiLedDebugMs_ = 0;
    ledPage_ = 1U;
    ledMaskValid_ = false;
    ws2812AutoWifiMode_ = true;
    ws2812AutoWifiApplied_ = false;
    ws2812AutoWifiConnectedLast_ = false;
    ws2812AutoWifiMqttLast_ = false;
    ws2812AutoWifiApModeLast_ = false;
    ws2812AutoWifiNormalLast_ = false;
    ws2812AutoWifiAlarmActiveLast_ = false;
    ws2812AutoWifiAlarmRedPhaseLast_ = false;
    lastLedApplyTryMs_ = 0;
    lastLedPageToggleMs_ = millis();
    lastClockCheckMs_ = 0;
    lastHomePeriodicRefreshMs_ = 0;
    lastNextionMotionWakeAttemptMs_ = 0;
    lastDisplayVersionProbeMs_ = 0;
    lastClockMinuteStamp_ = kInvalidClockStamp;
    lastClockDayStamp_ = kInvalidClockStamp;
    lastRtcFallbackAttemptMs_ = 0;
    lastRtcPushAttemptMs_ = 0;
    lastRtcPushDayStamp_ = kInvalidClockStamp;
    rtcFallbackCompleted_ = false;
    rtcPushPending_ = false;
    nextionVersionDetected_ = false;
    nextionMotionInputReady_ = false;
    nextionMotionActiveLast_ = false;
    nextionMotionReadErrorLogged_ = false;
    nextionVersion_[0] = '\0';
    activeConfigContextToken_ = 0U;
    nextConfigContextToken_ = 1U;
    alarmPageIndex_ = 0U;
    alarmPageCount_ = 1U;
    alarmRowCount_ = 0U;
    for (uint8_t i = 0; i < ConfigMenuModel::RowsPerPage; ++i) {
        alarmRowIds_[i] = AlarmId::None;
        alarmRowResettable_[i] = false;
    }
    snprintf(localeLang_, sizeof(localeLang_), "fr");
    localeGenerationSeen_ = 0U;
    refreshLocale_();
    phIoId_ = ioIdFromSlot(analogInputSlot(1));
    orpIoId_ = ioIdFromSlot(analogInputSlot(0));
    psiIoId_ = ioIdFromSlot(analogInputSlot(2));
    airTempIoId_ = ioIdFromSlot(analogInputSlot(5));
    poolLevelIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::PoolLevel));
    phLevelIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::PhLevel));
    chlorineLevelIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::ChlorineLevel));
    waterTempIoId_ = ioIdFromSlot(analogInputSlot(4));
    waterCounterIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::WaterMeter));
    phRuntimeIndex_ = kInvalidRuntimeIndex;
    orpRuntimeIndex_ = kInvalidRuntimeIndex;
    psiRuntimeIndex_ = kInvalidRuntimeIndex;
    waterTempRuntimeIndex_ = kInvalidRuntimeIndex;
    airTempRuntimeIndex_ = kInvalidRuntimeIndex;
    poolLevelRuntimeIndex_ = kInvalidRuntimeIndex;
    phLevelRuntimeIndex_ = kInvalidRuntimeIndex;
    chlorineLevelRuntimeIndex_ = kInvalidRuntimeIndex;
    waterCounterRuntimeIndex_ = kInvalidRuntimeIndex;
    refreshNetworkExpectations_();
    homeErrorMessage_[0] = '\0';
    applyWs2812AutoWifiProfile_();
    if (wsCfg.enabled && !ws2812Ready) {
        LOGW("WS2812 status LED init failed on gpio=%d", (int)wsCfg.gpio);
    }

    LOGI("HMI service registered with driver=%s led_panel_i2c=%s ws2812=%s",
         driver_ ? driver_->driverId() : "none",
         i2cBus_ ? "available" : "unavailable",
         ws2812Ready ? "on" : "off");
}

void HMIModule::onConfigLoaded(ConfigStore&, ServiceRegistry& services)
{
    if (!ioSvc_) ioSvc_ = services.get<IOServiceV2>(ServiceId::Io);
    nextionMotionInputReady_ = false;
    nextionMotionActiveLast_ = false;
    nextionMotionReadErrorLogged_ = false;
    lastNextionMotionWakeAttemptMs_ = 0U;
    domainStatusSvc_ = services.get<DomainStatusService>(ServiceId::DomainStatus);
    refreshNetworkExpectations_();
    refreshLocale_();
    applyOutputConfig_();
    applyFrontLedPanelConfig_();
    refreshHomeBindings_();
    queueHomePublish_(kHomePublishAll);
    applyLedMask_(true);
    ws2812AutoWifiApplied_ = false;
    applyWs2812AutoWifiProfile_();
}

void HMIModule::refreshNetworkExpectations_()
{
    wifiNetworkExpected_ = true;
    ethernetNetworkExpected_ = false;

    if (!cfgSvc_ || !cfgSvc_->toJsonModule) return;

    char jsonBuf[160] = {0};
    if (cfgSvc_->toJsonModule(cfgSvc_->ctx, "wifi", jsonBuf, sizeof(jsonBuf), nullptr)) {
        (void)findJsonBool_(jsonBuf, "enabled", wifiNetworkExpected_);
    }

    memset(jsonBuf, 0, sizeof(jsonBuf));
    if (cfgSvc_->toJsonModule(cfgSvc_->ctx, "ethernet", jsonBuf, sizeof(jsonBuf), nullptr)) {
        (void)findJsonBool_(jsonBuf, "enabled", ethernetNetworkExpected_);
    }
}

void HMIModule::onEventStatic_(const Event& e, void* user)
{
    HMIModule* self = static_cast<HMIModule*>(user);
    if (self) self->onEvent_(e);
}

bool HMIModule::resolveIoRuntimeIndex_(IoId ioId, uint8_t& outIndex) const
{
    outIndex = kInvalidRuntimeIndex;

    if (ioId == IO_ID_INVALID) return false;

    if (!ioSvc_ || !ioSvc_->count || !ioSvc_->idAt) return false;

    const uint8_t count = ioSvc_->count(ioSvc_->ctx);
    for (uint8_t i = 0; i < count; ++i) {
        IoId curId = IO_ID_INVALID;
        if (ioSvc_->idAt(ioSvc_->ctx, i, &curId) != IO_OK) continue;
        if (curId != ioId) continue;
        outIndex = i;
        return true;
    }
    return false;
}

void HMIModule::refreshHomeBindings_()
{
    if (cfgSvc_ && cfgSvc_->toJsonModule) {
        char jsonBuf[kPoolLogicSensorsJsonBufSize]{};
        bool truncated = false;
        bool sensorsTruncated = false;
        bool foundPoolLevel = false;
        bool foundPh = false;
        bool foundOrp = false;
        bool foundPsi = false;
        bool foundWaterTemp = false;
        bool foundAirTemp = false;
        bool foundPhLevel = false;
        bool foundChlorineLevel = false;
        bool foundWaterCounter = false;
        bool foundFiltrationSlot = false;
        bool foundPhPumpSlot = false;
        bool foundOrpPumpSlot = false;
        bool foundRobotSlot = false;
        bool foundFillingSlot = false;

        if (cfgSvc_->toJsonModule(cfgSvc_->ctx,
                                  kPoolLogicSensorsModule,
                                  jsonBuf,
                                  sizeof(jsonBuf),
                                  &truncated)) {
            sensorsTruncated = truncated;
            uint16_t ioId = (uint16_t)poolLevelIoId_;
            foundPoolLevel = findJsonUInt16_(jsonBuf, "pool_lvl_io_id", ioId);
            if (foundPoolLevel) {
                poolLevelIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)phIoId_;
            foundPh = findJsonUInt16_(jsonBuf, "ph_io_id", ioId);
            if (foundPh) {
                phIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)orpIoId_;
            foundOrp = findJsonUInt16_(jsonBuf, "dis_io_id", ioId);
            if (foundOrp) {
                orpIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)psiIoId_;
            foundPsi = findJsonUInt16_(jsonBuf, "psi_io_id", ioId);
            if (foundPsi) {
                psiIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)waterTempIoId_;
            foundWaterTemp = findJsonUInt16_(jsonBuf, "wat_temp_io_id", ioId);
            if (foundWaterTemp) {
                waterTempIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)airTempIoId_;
            foundAirTemp = findJsonUInt16_(jsonBuf, "air_temp_io_id", ioId);
            if (foundAirTemp) {
                airTempIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)phLevelIoId_;
            foundPhLevel = findJsonUInt16_(jsonBuf, "ph_lvl_io_id", ioId);
            if (foundPhLevel) {
                phLevelIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)chlorineLevelIoId_;
            foundChlorineLevel = findJsonUInt16_(jsonBuf, "chl_lvl_io_id", ioId);
            if (foundChlorineLevel) {
                chlorineLevelIoId_ = (IoId)ioId;
            }
            ioId = (uint16_t)waterCounterIoId_;
            foundWaterCounter = findJsonUInt16_(jsonBuf, "water_counter_io_id", ioId);
            if (foundWaterCounter) {
                waterCounterIoId_ = (IoId)ioId;
            }
        } else {
            LOGW("HMI poollogic sensors export failed");
        }

        truncated = false;
        memset(jsonBuf, 0, sizeof(jsonBuf));
        if (cfgSvc_->toJsonModule(cfgSvc_->ctx,
                                  kPoolLogicDeviceModule,
                                  jsonBuf,
                                  kPoolLogicDeviceJsonBufSize,
                                  &truncated)) {
            uint16_t slot = filtrationDeviceSlot_;
            foundFiltrationSlot = findJsonUInt16_(jsonBuf, "filtr_slot", slot);
            if (foundFiltrationSlot) {
                filtrationDeviceSlot_ = (uint8_t)slot;
            }
            slot = phPumpDeviceSlot_;
            foundPhPumpSlot = findJsonUInt16_(jsonBuf, "ph_pump_slot", slot);
            if (foundPhPumpSlot) {
                phPumpDeviceSlot_ = (uint8_t)slot;
            }
            slot = orpPumpDeviceSlot_;
            foundOrpPumpSlot = findJsonUInt16_(jsonBuf, "dis_pump_slot", slot);
            if (foundOrpPumpSlot) {
                orpPumpDeviceSlot_ = (uint8_t)slot;
            }
            slot = swgDeviceSlot_;
            if (findJsonUInt16_(jsonBuf, "swg_slot", slot) && slot < UINT8_MAX) swgDeviceSlot_ = (uint8_t)slot;
            slot = robotDeviceSlot_;
            foundRobotSlot = findJsonUInt16_(jsonBuf, "robot_slot", slot);
            if (foundRobotSlot) {
                robotDeviceSlot_ = (uint8_t)slot;
            }
            slot = heaterDeviceSlot_;
            if (findJsonUInt16_(jsonBuf, "heater_slot", slot) && slot < UINT8_MAX) heaterDeviceSlot_ = (uint8_t)slot;
            slot = fillingDeviceSlot_;
            foundFillingSlot = findJsonUInt16_(jsonBuf, "fill_slot", slot);
            if (foundFillingSlot) {
                fillingDeviceSlot_ = (uint8_t)slot;
            }

            LOGD("HMI poollogic cfg sensors_trunc=%u device_trunc=%u keys lvl=%u ph=%u orp=%u psi=%u wat=%u air=%u phlvl=%u chllvl=%u wc=%u filtr=%u php=%u orpp=%u robot=%u fill=%u",
                 sensorsTruncated ? 1U : 0U,
                 truncated ? 1U : 0U,
                 foundPoolLevel ? 1U : 0U,
                 foundPh ? 1U : 0U,
                 foundOrp ? 1U : 0U,
                 foundPsi ? 1U : 0U,
                 foundWaterTemp ? 1U : 0U,
                 foundAirTemp ? 1U : 0U,
                 foundPhLevel ? 1U : 0U,
                 foundChlorineLevel ? 1U : 0U,
                 foundWaterCounter ? 1U : 0U,
                 foundFiltrationSlot ? 1U : 0U,
                 foundPhPumpSlot ? 1U : 0U,
                 foundOrpPumpSlot ? 1U : 0U,
                 foundRobotSlot ? 1U : 0U,
                 foundFillingSlot ? 1U : 0U);
        } else {
            LOGW("HMI poollogic device export failed");
        }
    }

    (void)resolveIoRuntimeIndex_(phIoId_, phRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(orpIoId_, orpRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(psiIoId_, psiRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(waterTempIoId_, waterTempRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(airTempIoId_, airTempRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(poolLevelIoId_, poolLevelRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(phLevelIoId_, phLevelRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(chlorineLevelIoId_, chlorineLevelRuntimeIndex_);
    (void)resolveIoRuntimeIndex_(waterCounterIoId_, waterCounterRuntimeIndex_);

    LOGD("HMI home bindings ph=%u(rt=%u) orp=%u(rt=%u) psi=%u(rt=%u) wat=%u(rt=%u) air=%u(rt=%u) lvl=%u(rt=%u)",
         (unsigned)phIoId_,
         (unsigned)phRuntimeIndex_,
         (unsigned)orpIoId_,
         (unsigned)orpRuntimeIndex_,
         (unsigned)psiIoId_,
         (unsigned)psiRuntimeIndex_,
         (unsigned)waterTempIoId_,
         (unsigned)waterTempRuntimeIndex_,
         (unsigned)airTempIoId_,
         (unsigned)airTempRuntimeIndex_,
         (unsigned)poolLevelIoId_,
         (unsigned)poolLevelRuntimeIndex_);
}

bool HMIModule::readPoolOperatingConfiguration_(PoolOperatingConfiguration& config) const
{
    config = {};
    const auto* service = services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr;
    if (!service || !service->getOperatingConfiguration ||
        !service->getOperatingConfiguration(service->ctx, &config)) {
        config = {};
        return false;
    }
    return true;
}

bool HMIModule::readPidSetpoints_(float& phSetpoint, float& orpSetpoint) const
{
    phSetpoint = 0.0f;
    orpSetpoint = 0.0f;
    if (!cfgSvc_ || !cfgSvc_->toJsonModule) return false;

    char jsonBuf[kPoolLogicModeJsonBufSize]{};
    bool truncated = false;
    if (!cfgSvc_->toJsonModule(cfgSvc_->ctx,
                               kPoolLogicPhModule,
                               jsonBuf,
                               sizeof(jsonBuf),
                               &truncated)) {
        return false;
    }

    bool found = false;
    float value = 0.0f;
    if (findJsonFloat_(jsonBuf, "ph_setpoint", value)) {
        phSetpoint = value;
        found = true;
    }

    memset(jsonBuf, 0, sizeof(jsonBuf));
    truncated = false;
    if (cfgSvc_->toJsonModule(cfgSvc_->ctx,
                              kPoolLogicChlorineModule,
                              jsonBuf,
                              sizeof(jsonBuf),
                              &truncated) &&
        findJsonFloat_(jsonBuf, "dis_setpoint", value)) {
        orpSetpoint = value;
        found = true;
    }
    return found;
}

bool HMIModule::readPoolDeviceActualOn_(uint8_t slot, bool& on) const
{
    on = false;
    if (!dsSvc_ || !dsSvc_->store) return false;
    PoolDeviceRuntimeStateEntry state{};
    if (!poolDeviceRuntimeState(*dsSvc_->store, slot, state)) return false;
    on = state.actualOn;
    return true;
}

bool HMIModule::isAlarmActive_(AlarmId id) const
{
    return alarmSvc_ && alarmSvc_->isActive && alarmSvc_->isActive(alarmSvc_->ctx, id);
}

bool HMIModule::isWaterLevelLow_() const
{
    if (isAlarmActive_(AlarmId::PoolWaterLevelLow)) return true;
    if (!ioSvc_ || !ioSvc_->readDigital) return false;
    if (poolLevelIoId_ == IO_ID_INVALID) return false;

    uint8_t levelLow = 0U;
    if (ioSvc_->readDigital(ioSvc_->ctx, poolLevelIoId_, &levelLow, nullptr, nullptr) != IO_OK) return false;
    return levelLow != 0U;
}

uint32_t HMIModule::buildHomeStateBits_() const
{
    uint32_t bits = 0U;
    // One persisted setting for UART and RemoteDisplay UDP. A TFT without
    // both Home pages ignores this bit and remains on Christophe's Origin.
    if (strcmp(cfgData_.nextionHomeSkin, "anim") == 0) {
        bits |= (1UL << HMI_HOME_STATE_ANIM_SKIN);
    }
    PoolOperatingConfiguration modes{};

    if (dsSvc_ && dsSvc_->store) {
        PoolDeviceRuntimeStateEntry state{};
        if (poolDeviceRuntimeState(*dsSvc_->store, filtrationDeviceSlot_, state) && state.actualOn) {
            bits |= (1UL << HMI_HOME_STATE_FILTER_PUMP_ON);
        }
        if (poolDeviceRuntimeState(*dsSvc_->store, phPumpDeviceSlot_, state) && state.actualOn) {
            bits |= (1UL << HMI_HOME_STATE_PH_PUMP_ON);
        }
        uint8_t treatmentSlot = UINT8_MAX;
        bool electrolysis = false;
        if (resolveTreatmentDevice_(treatmentSlot, electrolysis) &&
            poolDeviceRuntimeState(*dsSvc_->store, treatmentSlot, state) && state.actualOn) {
            bits |= (1UL << HMI_HOME_STATE_ORP_PUMP_ON);
        }
        if (poolDeviceRuntimeState(*dsSvc_->store, robotDeviceSlot_, state) && state.actualOn) {
            bits |= (1UL << HMI_HOME_STATE_ROBOT_ON);
        }
        if (poolDeviceRuntimeState(*dsSvc_->store, lightsDeviceSlot_, state) && state.actualOn) {
            bits |= (1UL << HMI_HOME_STATE_LIGHTS_ON);
        }
        if (poolDeviceRuntimeState(*dsSvc_->store, heaterDeviceSlot_, state) && state.actualOn) {
            bits |= (1UL << HMI_HOME_STATE_HEATER_ON);
        }
        if (poolDeviceRuntimeState(*dsSvc_->store, fillingDeviceSlot_, state) && state.actualOn) {
            bits |= (1UL << HMI_HOME_STATE_FILLING_ON);
        }
        if (isNetworkConnected_(dsSvc_)) bits |= (1UL << HMI_HOME_STATE_WIFI_READY);
        if (mqttReady(*dsSvc_->store)) bits |= (1UL << HMI_HOME_STATE_MQTT_READY);
        // Keep bit 7 and bit 8 semantics unchanged for every older display.
        // RSSI represents the actual ESP32 station signal, never Ethernet.
        if (wifiSvc_ && wifiSvc_->isConnected &&
            wifiSvc_->isConnected(wifiSvc_->ctx) && wifiSvc_->getRssi) {
            const uint8_t level = HmiWifiRssi::levelFromRssi(wifiSvc_->getRssi(wifiSvc_->ctx));
            bits = HmiWifiRssi::withLevel(bits, level);
        }
    }

    (void)readPoolOperatingConfiguration_(modes);
    if (modes.filtrationAutoMode) bits |= (1UL << HMI_HOME_STATE_AUTO_MODE);
    if (modes.phAutoMode) bits |= (1UL << HMI_HOME_STATE_PH_AUTO_MODE);
    if (modes.orpAutoMode) bits |= (1UL << HMI_HOME_STATE_ORP_AUTO_MODE);
    if (poolFrostProtection(modes.operatingMode)) bits |= (1UL << HMI_HOME_STATE_WINTER_MODE);

    if (modes.available) bits |= hmiHomePhCorrectionBits(modes.phCorrection);
    const auto* service = services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr;
    PoolCharacteristics characteristics;
    if (service && service->getCharacteristics &&
        service->getCharacteristics(service->ctx, &characteristics) && characteristics.available) {
        bits |= hmiHomeDisinfectionBits(characteristics.disinfectionMethod);
    }
    return bits;
}

uint32_t HMIModule::buildHomeAlarmBits_() const
{
    uint32_t bits = 0U;
    if (isWaterLevelLow_()) bits |= (1UL << HMI_HOME_ALARM_WATER_LEVEL_LOW);
    if (isAlarmActive_(AlarmId::PoolPhTankLow)) bits |= (1UL << HMI_HOME_ALARM_PH_TANK_LOW);
    if (isAlarmActive_(AlarmId::PoolChlorineTankLow)) bits |= (1UL << HMI_HOME_ALARM_CHLORINE_TANK_LOW);
    if (isAlarmActive_(AlarmId::PoolPhPumpMaxUptime)) bits |= (1UL << HMI_HOME_ALARM_PH_PUMP_RUNTIME);
    if (isAlarmActive_(AlarmId::PoolChlorinePumpMaxUptime)) bits |= (1UL << HMI_HOME_ALARM_ORP_PUMP_RUNTIME);
    if (isAlarmActive_(AlarmId::PoolPsiLow) || isAlarmActive_(AlarmId::PoolPsiHigh)) {
        bits |= (1UL << HMI_HOME_ALARM_PSI);
    }
    return bits;
}

bool HMIModule::publishHomeText_(HmiHomeTextField field)
{
    if (!driver_) return false;

    IoId ioId = IO_ID_INVALID;
    char value[32]{};
    // Anim-only opt-in fields: numbers are authoritative, never sample art.
    // Unknown, stale, unconfigured or ambiguous inputs remain "--".
    if (field >= HmiHomeTextField::PressureBar &&
        field <= HmiHomeTextField::WaterCounterIndex) {
        snprintf(value, sizeof(value), "--");
        const DataStore* store = dsSvc_ ? dsSvc_->store : nullptr;
        double number = 0.0;
        ValueMetadata metadata{};
        switch (field) {
            case HmiHomeTextField::PressureBar:
                if (psiIoId_ >= IO_ID_AI_BASE && psiIoId_ < IO_ID_AO_BASE &&
                    readAnimNumber_(store, ValueIds::Analog + (psiIoId_ - IO_ID_AI_BASE),
                                    number, metadata)) {
                    // A unitless sensor has no trustworthy pressure scale.
                    // A configured Flow.io 'Bar' display unit must not
                    // incorrectly suppress a valid pressure and its needle.
                    if (strcmp(metadata.displayUnit, "bar") == 0 ||
                        strcmp(metadata.displayUnit, "Bar") == 0 ||
                        strcmp(metadata.displayUnit, "BAR") == 0) {
                        snprintf(value, sizeof(value), "%.2f", number);
                    } else if (strcmp(metadata.displayUnit, "psi") == 0 ||
                               strcmp(metadata.displayUnit, "PSI") == 0) {
                        snprintf(value, sizeof(value), "%.2f", number * 0.0689475729);
                    }
                }
                break;
            case HmiHomeTextField::WaterTotalM3:
                if (waterCounterIoId_ >= IO_ID_DI_BASE &&
                    waterCounterIoId_ < IO_ID_DI_BASE + (ValueIds::PulseRate - ValueIds::Digital) &&
                    readAnimNumber_(store, ValueIds::Total + (waterCounterIoId_ - IO_ID_DI_BASE),
                                    number, metadata) &&
                    metadata.aggregation == AggregationMode::Counter &&
                    metadata.source == ValueIds::Digital + (waterCounterIoId_ - IO_ID_DI_BASE) &&
                    isfinite(metadata.scale) && metadata.scale > 0.0 && number >= 0.0) {
                    // Mode 1's C0 is L/pulse: Total is in litres even though the
                    // affine ValueRegistry metadata has no display unit set.
                    // Never mistake Mode 2 (rate-only) for a cumulative reading.
                    if (strcmp(metadata.displayUnit, "m3") == 0) {
                        snprintf(value, sizeof(value), "%.3f", number);
                    } else if (metadata.displayUnit[0] == '\0' ||
                               strcmp(metadata.displayUnit, "L") == 0 ||
                               strcmp(metadata.displayUnit, "l") == 0) {
                        snprintf(value, sizeof(value), "%.3f", number / 1000.0);
                    }
                }
                break;
            case HmiHomeTextField::WaterCounterIndex:
                // The Anime screen explicitly labels this display "L".
                // A raw pulse index is NOT a litre count when C0 != 1 L/pulse.
                // Keep the 0..9-digit field protocol ID, but publish the
                // authoritative Mode-1 scaled Total in whole litres instead.
                // Rate-only Mode 2 or ambiguous units must remain "--".
                if (waterCounterIoId_ >= IO_ID_DI_BASE &&
                    waterCounterIoId_ < IO_ID_DI_BASE + (ValueIds::PulseRate - ValueIds::Digital) &&
                    readAnimNumber_(store, ValueIds::Total + (waterCounterIoId_ - IO_ID_DI_BASE),
                                    number, metadata) &&
                    metadata.aggregation == AggregationMode::Counter &&
                    metadata.source == ValueIds::Digital + (waterCounterIoId_ - IO_ID_DI_BASE) &&
                    isfinite(metadata.scale) && metadata.scale > 0.0 && number >= 0.0) {
                    double litres = number;
                    if (strcmp(metadata.displayUnit, "m3") == 0) {
                        litres = number * 1000.0;
                    } else if (metadata.displayUnit[0] != '\0' &&
                               strcmp(metadata.displayUnit, "L") != 0 &&
                               strcmp(metadata.displayUnit, "l") != 0) {
                        break;
                    }
                    if (isfinite(litres) && litres >= 0.0 && litres < 999999999.5) {
                        // Nine numeric positions, leading zeros as on a physical
                        // counter: 000000000 through 999999999 litres.
                        snprintf(value, sizeof(value), "%09.0f", litres);
                    }
                }
                break;
            case HmiHomeTextField::TankPhPercent:
            case HmiHomeTextField::TankTreatmentPercent: {
                const uint8_t slot = field == HmiHomeTextField::TankPhPercent
                    ? phPumpDeviceSlot_ : orpPumpDeviceSlot_;
                if (readAnimNumber_(store, InternalAnalogSources::tankId(
                        slot, InternalAnalogSources::TankMetric::FillPercent),
                                    number, metadata) && number >= 0.0 && number <= 100.0)
                    snprintf(value, sizeof(value), "%.0f", number);
                break;
            }
            case HmiHomeTextField::WeatherCode:
                // AiInsight weather is not currently an authoritative HMI field.
                // Keep unavailable until an explicit, fresh weather-service binding exists.
                break;
            case HmiHomeTextField::FlowM3H: {
                // Prefer the known pool sensor, but allow a single independent
                // mode-2 flow meter. Never choose arbitrarily among two meters.
                const uint8_t preferred =
                    waterCounterIoId_ >= IO_ID_DI_BASE &&
                    waterCounterIoId_ < IO_ID_DI_BASE + 16U
                    ? (uint8_t)(waterCounterIoId_ - IO_ID_DI_BASE) : 0xFFU;
                bool selected = false;
                double selectedFlow = 0.0;
                for (uint8_t i = 0U; i < 16U; ++i) {
                    double flow = 0.0;
                    ValueMetadata flowMetadata{};
                    if (!readAnimNumber_(store, ValueIds::ConvertedRate + i,
                                         number, flowMetadata) ||
                        !animFlowToM3h_(number, flowMetadata.displayUnit, flow))
                        continue;
                    if (i == preferred) {
                        selected = true;
                        selectedFlow = flow;
                        break;
                    }
                    if (selected) {
                        selected = false;  // Ambiguous: do not guess a sensor.
                        break;
                    }
                    selected = true;
                    selectedFlow = flow;
                }
                if (selected) snprintf(value, sizeof(value), "%.2f", selectedFlow);
                break;
            }
            case HmiHomeTextField::FiltrationRpm:
                if (readAnimNumber_(store, SerialEquipmentValues::id(
                        filtrationDeviceSlot_, EquipmentMetric::Observed), number, metadata) && number >= 0.0) {
                    // A bare number means RPM for the HMI; a percentage carries its unit.
                    if (strcmp(metadata.displayUnit, "rpm") == 0) snprintf(value, sizeof(value), "%.0f", number);
                    else if (strcmp(metadata.displayUnit, "%") == 0) snprintf(value, sizeof(value), "%.0f %%", number);
                }
                break;
            case HmiHomeTextField::PacSetpointC:
                if (cfgSvc_ && cfgSvc_->toJsonModule) {
                    char heaterJson[kPoolLogicModeJsonBufSize]{};
                    bool truncated = false;
                    float target = 0.0f;
                    if (cfgSvc_->toJsonModule(cfgSvc_->ctx, kPoolLogicHeaterModule,
                                              heaterJson, sizeof(heaterJson), &truncated) &&
                        !truncated && findJsonFloat_(heaterJson, "heater_setpoint", target) &&
                        isfinite(target))
                        snprintf(value, sizeof(value), "%.0f°", (double)target);
                }
                break;
            default:
                break;
        }
        return driver_->publishHomeText(field, value);
    }

    if (field == HmiHomeTextField::ErrorMessage) {
        snprintf(value, sizeof(value), "%s", homeErrorMessage_);
        return driver_->publishHomeText(field, value);
    }
    if (field == HmiHomeTextField::Date) {
        return true;
    }
    if (field == HmiHomeTextField::Time ||
        field == HmiHomeTextField::DayText ||
        field == HmiHomeTextField::MonthText) {
        struct tm local{};
        bool hasTime = timeSvc_ &&
                       timeSvc_->isSynced &&
                       timeSvc_->epoch &&
                       timeSvc_->isSynced(timeSvc_->ctx);
        if (hasTime) {
            const time_t epoch = (time_t)timeSvc_->epoch(timeSvc_->ctx);
            hasTime = localtime_r(&epoch, &local) != nullptr;
        }

        if (field == HmiHomeTextField::Time) {
            if (hasTime) {
                snprintf(value, sizeof(value), "%02d:%02d", local.tm_hour, local.tm_min);
            } else {
                snprintf(value, sizeof(value), "--:--");
            }
        } else if (field == HmiHomeTextField::DayText) {
            if (hasTime && local.tm_wday >= 0 && local.tm_wday < 7) {
                snprintf(value, sizeof(value), "%s", kDayNamesFr[local.tm_wday]);
            } else {
                snprintf(value, sizeof(value), "--");
            }
        } else {
            if (hasTime && local.tm_mon >= 0 && local.tm_mon < 12) {
                snprintf(value, sizeof(value), "%s", kMonthNamesFr[local.tm_mon]);
            } else {
                snprintf(value, sizeof(value), "----");
            }
        }
        return driver_->publishHomeText(field, value);
    }

    switch (field) {
        case HmiHomeTextField::WaterTemp:
            ioId = waterTempIoId_;
            break;
        case HmiHomeTextField::AirTemp:
            ioId = airTempIoId_;
            break;
        case HmiHomeTextField::Ph:
            ioId = phIoId_;
            break;
        case HmiHomeTextField::Orp:
            ioId = orpIoId_;
            break;
        default:
            return false;
    }

    float rawValue = 0.0f;
    const bool hasValue = dsSvc_ && dsSvc_->store &&
        readSharedAnalogValue_(dsSvc_->store, ioId, rawValue);

    switch (field) {
        case HmiHomeTextField::WaterTemp:
            if (hasValue) snprintf(value, sizeof(value), "%.1f%s", (double)rawValue, kNextionDegreeC);
            else snprintf(value, sizeof(value), "--.-%s", kNextionDegreeC);
            break;
        case HmiHomeTextField::AirTemp:
            if (hasValue) snprintf(value, sizeof(value), "%.1f%s", (double)rawValue, kNextionDegreeC);
            else snprintf(value, sizeof(value), "--.-%s", kNextionDegreeC);
            break;
        case HmiHomeTextField::Ph:
            if (hasValue) snprintf(value, sizeof(value), "%.2f", (double)rawValue);
            else snprintf(value, sizeof(value), "--.--");
            break;
        case HmiHomeTextField::Orp:
            if (hasValue) snprintf(value, sizeof(value), "%.0f", (double)rawValue);
            else snprintf(value, sizeof(value), "---");
            break;
        default:
            return false;
    }

    return driver_->publishHomeText(field, value);
}

bool HMIModule::publishHomeGaugePercent_(HmiHomeGaugeField field)
{
    if (!driver_) return false;

    IoId ioId = IO_ID_INVALID;
    float setpoint = 0.0f;
    float phSetpoint = 0.0f;
    float orpSetpoint = 0.0f;
    (void)readPidSetpoints_(phSetpoint, orpSetpoint);

    switch (field) {
        case HmiHomeGaugeField::PhPercent:
            ioId = phIoId_;
            setpoint = phSetpoint;
            break;
        case HmiHomeGaugeField::OrpPercent:
            ioId = orpIoId_;
            setpoint = orpSetpoint;
            break;
        default:
            return false;
    }

    float rawValue = 0.0f;
    const bool hasValue = dsSvc_ && dsSvc_->store &&
        readSharedAnalogValue_(dsSvc_->store, ioId, rawValue);

    // V7 3.5in and dual 5/7in Anim pages use different *fixed* dial
    // endpoints. Legacy V2/V6 gauges retain their ±30% PID-relative scale.
    // Only the explicit Anim selection selects the new 800x480 mapping.
    const bool usesAbsoluteBands = driver_->hasDisplayVersion() &&
        driver_->displayVersion() &&
        strcmp(driver_->displayVersion(), "7.0.0") == 0;
    HmiDisplayIdentity activeScreen{};
    const bool hasActiveScreen = getActiveDisplayIdentity_(&activeScreen);
    const bool isDual800Screen = hasActiveScreen &&
        (strcmp(activeScreen.compatibility, "NX8048P050_011") == 0 ||
         strcmp(activeScreen.compatibility, "NX8048P070_011") == 0);
    const bool usesAnim800Bands = usesAbsoluteBands && isDual800Screen &&
        strcmp(cfgData_.nextionHomeSkin, "anim") == 0;
    const uint16_t percent = !hasValue ? 140U :
        (usesAnim800Bands ? gaugePercentForNextionAnim800_(rawValue, field)
         : usesAbsoluteBands ? gaugePercentForNextion35V7_(rawValue, field)
         : gaugePercentFromSetpoint_(rawValue, setpoint));
    return driver_->publishHomeGaugePercent(field, percent);
}

bool HMIModule::publishHomeStateBits_()
{
    return driver_ && driver_->publishHomeStateBits(buildHomeStateBits_());
}

bool HMIModule::publishHomeAlarmBits_()
{
    return driver_ && driver_->publishHomeAlarmBits(buildHomeAlarmBits_());
}

bool HMIModule::validateDriverDisplayVersion_(bool requireDetection)
{
    if (!driver_) return true;
    if (!driver_->hasDisplayVersion()) {
        if (!requireDetection) return true;
        LOGW("Ecran Nextion version non detectee. Affichage Nextion desactive.");
        displayDisabledByVersion_ = true;
        applyOutputConfig_();
        return false;
    }

    const char* version = driver_->displayVersion();
    if (nextionVersionDetected_ && strcmp(nextionVersion_, version ? version : "") == 0) {
        return isSupportedNextionDisplayVersion_(version);
    }

    nextionVersionDetected_ = true;
    strncpy(nextionVersion_, version ? version : "", sizeof(nextionVersion_) - 1U);
    nextionVersion_[sizeof(nextionVersion_) - 1U] = '\0';
    LOGI("Ecran Nextion version %s detecte driver=%s.",
         nextionVersion_,
         driver_->driverId());

    if (!isSupportedNextionDisplayVersion_(nextionVersion_)) {
        LOGW("Ecran Nextion version %s non supportee (supportees %s, %s et %s). Affichage Nextion desactive.",
             nextionVersion_,
             kNextionDisplayVersionExpected,
             kNextionLegacyV6DisplayVersion,
             kNextionLegacyV2DisplayVersion);
        displayDisabledByVersion_ = true;
        applyOutputConfig_();
        return false;
    }

    if (driver_->isLegacyV2()) {
        LOGI("Ecran Nextion V2 detecte: rendu Home aligne V1 avec jauges percent.");
    }
    viewDirty_ = true;
    rtcPushPending_ = true;
    lastRtcPushAttemptMs_ = 0;
    queueHomePublish_(kHomePublishAll);
    return true;
}

bool HMIModule::readNextionRtcAndSetTime_()
{
    if (!driver_ || !timeSvc_ || !timeSvc_->setExternalEpoch) return false;

    HmiRtcDateTime rtc{};
    const uint16_t timeoutMs =
        (driver_ == static_cast<IHmiDriver*>(&remoteUdp_)) ? kRemoteNextionRtcReadTimeoutMs : kLocalNextionRtcReadTimeoutMs;
    if (!driver_->readRtc(rtc, timeoutMs)) {
        LOGW("HMI Nextion RTC read failed");
        return false;
    }

    uint64_t epoch = 0ULL;
    if (!rtcDateTimeToEpoch_(rtc, epoch)) {
        LOGW("HMI Nextion RTC invalid %u-%02u-%02u %02u:%02u:%02u",
             (unsigned)rtc.year,
             (unsigned)rtc.month,
             (unsigned)rtc.day,
             (unsigned)rtc.hour,
             (unsigned)rtc.minute,
             (unsigned)rtc.second);
        return false;
    }

    if (!timeSvc_->setExternalEpoch(timeSvc_->ctx, epoch)) {
        LOGW("HMI external RTC import rejected epoch=%llu", (unsigned long long)epoch);
        return false;
    }

    LOGI("HMI imported Nextion RTC %u-%02u-%02u %02u:%02u:%02u",
         (unsigned)rtc.year,
         (unsigned)rtc.month,
         (unsigned)rtc.day,
         (unsigned)rtc.hour,
         (unsigned)rtc.minute,
         (unsigned)rtc.second);
    return true;
}

bool HMIModule::pushEspTimeToNextionRtc_()
{
    if (!driver_ || !timeSvc_ || !timeSvc_->epoch) return false;

    const uint64_t epoch = timeSvc_->epoch(timeSvc_->ctx);
    HmiRtcDateTime rtc{};
    if (!epochToRtcDateTime_(epoch, rtc)) return false;

    if (!driver_->writeRtc(rtc)) {
        LOGW("HMI Nextion RTC write failed");
        return false;
    }

    LOGI("HMI pushed ESP time to Nextion RTC %u-%02u-%02u %02u:%02u:%02u",
         (unsigned)rtc.year,
         (unsigned)rtc.month,
         (unsigned)rtc.day,
         (unsigned)rtc.hour,
         (unsigned)rtc.minute,
         (unsigned)rtc.second);
    return true;
}

bool HMIModule::readRtcSvc_(HmiRtcDateTime* out, uint16_t timeoutMs)
{
    if (!out || !driver_ || !driverReady_) return false;
    return driver_->readRtc(*out, timeoutMs);
}

bool HMIModule::writeRtcSvc_(const HmiRtcDateTime* value)
{
    if (!value || !driver_ || !driverReady_) return false;
    return driver_->writeRtc(*value);
}

void HMIModule::resetClockPublishStamps_()
{
    lastClockMinuteStamp_ = kInvalidClockStamp;
    lastClockDayStamp_ = kInvalidClockStamp;
}

void HMIModule::serviceRtcBridge_(uint32_t nowMs)
{
    (void)nowMs;
}

void HMIModule::queueHomePublish_(uint32_t mask)
{
    if (mask == 0U) return;
    uint32_t before = 0U;
    uint32_t after = 0U;
    portENTER_CRITICAL(&homePublishMux_);
    before = homePublishMask_;
    homePublishMask_ |= mask;
    after = homePublishMask_;
    portEXIT_CRITICAL(&homePublishMux_);
    if (after == before) {
        static uint32_t noChangeCount = 0U;
        static uint32_t lastNoChangeLogMs = 0U;
        ++noChangeCount;
        const uint32_t now = millis();
        if (lastNoChangeLogMs == 0U ||
            (uint32_t)(now - lastNoChangeLogMs) >= 5000U) {
            LOGD("HMI Home queue unchanged mask=0x%03lx pending=0x%03lx repeats=%lu home=%d cfg=%d alarm=%d",
                 (unsigned long)mask,
                 (unsigned long)after,
                 (unsigned long)noChangeCount,
                 homePageVisible_ ? 1 : 0,
                 configMenuActive_ ? 1 : 0,
                 alarmPageActive_ ? 1 : 0);
            noChangeCount = 0U;
            lastNoChangeLogMs = now;
        }
        return;
    }
    LOGD("HMI Home queue add=0x%03lx pending:0x%03lx->0x%03lx home=%d cfg=%d alarm=%d",
         (unsigned long)mask,
         (unsigned long)before,
         (unsigned long)after,
         homePageVisible_ ? 1 : 0,
         configMenuActive_ ? 1 : 0,
         alarmPageActive_ ? 1 : 0);
}

void HMIModule::queueClockPublishIfDue_(uint32_t nowMs)
{
    if (!driver_ || !driverReady_) return;
    if ((uint32_t)(nowMs - lastClockCheckMs_) < kClockPublishCheckMs) return;
    lastClockCheckMs_ = nowMs;

    const bool synced = timeSvc_ &&
                        timeSvc_->isSynced &&
                        timeSvc_->epoch &&
                        timeSvc_->isSynced(timeSvc_->ctx);
    if (!synced) {
        if (lastClockMinuteStamp_ != kInvalidClockStamp || lastClockDayStamp_ != kInvalidClockStamp) {
            lastClockMinuteStamp_ = kInvalidClockStamp;
            lastClockDayStamp_ = kInvalidClockStamp;
            queueHomePublish_(kHomePublishTime | kHomePublishDate);
        }
        return;
    }

    const time_t epoch = (time_t)timeSvc_->epoch(timeSvc_->ctx);
    struct tm local{};
    if (!localtime_r(&epoch, &local)) return;

    const uint32_t year = (uint32_t)(local.tm_year + 1900);
    const uint32_t minuteStamp = (year * 1000000UL) +
                                 ((uint32_t)local.tm_yday * 1440UL) +
                                 ((uint32_t)local.tm_hour * 60UL) +
                                 (uint32_t)local.tm_min;
    const uint32_t dayStamp = (year * 1000UL) + (uint32_t)local.tm_yday;

    uint32_t mask = 0U;
    if (minuteStamp != lastClockMinuteStamp_) {
        lastClockMinuteStamp_ = minuteStamp;
        mask |= kHomePublishTime;
    }
    if (dayStamp != lastClockDayStamp_) {
        lastClockDayStamp_ = dayStamp;
        mask |= kHomePublishDate;
    }
    queueHomePublish_(mask);
}

bool HMIModule::functionsPageVisible_() const
{
    HmiDisplayIdentity identity{};
    return observedDisplayPage_ == NextionPagePolicy::FunctionsPage35V7 &&
           !homePageVisible_ && !configMenuActive_ && !alarmPageActive_ &&
           getActiveDisplayIdentity_(&identity) &&
           NextionPagePolicy::isFunctionsPage(observedDisplayPage_, identity,
                                              driver_ ? driver_->displayVersion() : nullptr);
}

void HMIModule::flushHomePublish_()
{
    if (!driver_ || !driverReady_) return;
    const bool stateOnly = functionsPageVisible_();
    if (!homePageVisible_ && !stateOnly) return;

    uint32_t pending = 0U;
    portENTER_CRITICAL(&homePublishMux_);
    pending = homePublishMask_;
    portEXIT_CRITICAL(&homePublishMux_);
    if (stateOnly) pending &= kHomePublishStateBits;
    if (pending == 0U) return;

    uint32_t sent = 0U;
    if ((pending & kHomePublishWaterTemp) != 0U && publishHomeText_(HmiHomeTextField::WaterTemp)) {
        sent |= kHomePublishWaterTemp;
    }
    if ((pending & kHomePublishAirTemp) != 0U && publishHomeText_(HmiHomeTextField::AirTemp)) {
        sent |= kHomePublishAirTemp;
    }
    if ((pending & kHomePublishPh) != 0U && publishHomeText_(HmiHomeTextField::Ph)) {
        sent |= kHomePublishPh;
    }
    if ((pending & kHomePublishOrp) != 0U && publishHomeText_(HmiHomeTextField::Orp)) {
        sent |= kHomePublishOrp;
    }
    if ((pending & kHomePublishPhGauge) != 0U &&
        publishHomeGaugePercent_(HmiHomeGaugeField::PhPercent)) {
        sent |= kHomePublishPhGauge;
    }
    if ((pending & kHomePublishOrpGauge) != 0U &&
        publishHomeGaugePercent_(HmiHomeGaugeField::OrpPercent)) {
        sent |= kHomePublishOrpGauge;
    }
    if ((pending & kHomePublishStateBits) != 0U && publishHomeStateBits_()) {
        sent |= kHomePublishStateBits;
    }
    if ((pending & kHomePublishAlarmBits) != 0U && publishHomeAlarmBits_()) {
        sent |= kHomePublishAlarmBits;
    }
    if ((pending & kHomePublishTime) != 0U && publishHomeText_(HmiHomeTextField::Time)) {
        sent |= kHomePublishTime;
    }
    if ((pending & kHomePublishDate) != 0U &&
        publishHomeText_(HmiHomeTextField::DayText) &&
        publishHomeText_(HmiHomeTextField::MonthText)) {
        sent |= kHomePublishDate;
    }
    if ((pending & kHomePublishErrorMessage) != 0U && publishHomeText_(HmiHomeTextField::ErrorMessage)) {
        sent |= kHomePublishErrorMessage;
    }
    // Older Origin / 3.5 TFTs never negotiate Anim capabilities.
    // Clear optional bits for them; only Anim 800x480 gets these field IDs.
    for (uint8_t index = 0U; index < 9U; ++index) {
        const uint32_t flag = kHomePublishPsi << index;
        if ((pending & flag) == 0U) continue;
        if (!animTelemetryEnabled_ ||
            publishHomeText_((HmiHomeTextField)((uint8_t)HmiHomeTextField::PressureBar + index)))
            sent |= flag;
    }

    if (sent == 0U) {
        LOGD("HMI Home flush no-progress pending=0x%03lx sleep=%d home=%d driver=%s",
             (unsigned long)pending,
             isDisplaySleeping_() ? 1 : 0,
             homePageVisible_ ? 1 : 0,
             driver_ ? driver_->driverId() : "none");
        return;
    }

    portENTER_CRITICAL(&homePublishMux_);
    homePublishMask_ &= ~sent;
    const uint32_t remaining = homePublishMask_;
    portEXIT_CRITICAL(&homePublishMux_);
    LOGD("HMI Home flush sent=0x%03lx pending=0x%03lx remain=0x%03lx",
         (unsigned long)sent,
         (unsigned long)pending,
         (unsigned long)remaining);
}

void HMIModule::applyWs2812AutoWifiProfile_()
{
    updateHmiLedConditions_();
}

void HMIModule::updateHmiLedConditions_()
{
    if (!ws2812AutoWifiMode_) return;

    bool alarmActive = false;
    if (alarmSvc_ && alarmSvc_->activeCount) {
        alarmActive = (alarmSvc_->activeCount(alarmSvc_->ctx) > 0U);
    }

    const bool networkExpected = wifiNetworkExpected_ || ethernetNetworkExpected_;
    const bool networkLost = networkExpected && !isNetworkConnected_(dsSvc_);
    const bool domainSlotError = hasDomainSlotError_();

    ws2812StatusLed_.setCondition(HmiLedCondition::AlarmActive, alarmActive);
    ws2812StatusLed_.setCondition(HmiLedCondition::DomainSlotError, domainSlotError);
    ws2812StatusLed_.setCondition(HmiLedCondition::NetworkLost, networkLost);
    ws2812AutoWifiApplied_ = true;
}

bool HMIModule::hasDomainSlotError_() const
{
    return domainStatusSvc_ &&
           domainStatusSvc_->hasDomainSlotError &&
           domainStatusSvc_->hasDomainSlotError(domainStatusSvc_->ctx);
}

bool HMIModule::firstDomainSlotError_(DomainSlotStatus& outStatus) const
{
    outStatus = DomainSlotStatus{};
    return domainStatusSvc_ &&
           domainStatusSvc_->firstError &&
           domainStatusSvc_->firstError(domainStatusSvc_->ctx, &outStatus);
}

const char* HMIModule::hmiLedDisplayStateName_(HmiLedDisplayState state)
{
    switch (state) {
        case HmiLedDisplayState::AlarmActive: return "AlarmActive";
        case HmiLedDisplayState::DomainSlotError: return "DomainSlotError";
        case HmiLedDisplayState::CaptivePortalActive: return "CaptivePortalActive";
        case HmiLedDisplayState::OtaInProgress: return "OtaInProgress";
        case HmiLedDisplayState::NetworkLost: return "NetworkLost";
        case HmiLedDisplayState::Booting: return "Booting";
        case HmiLedDisplayState::Normal: return "Normal";
        default: return "Unknown";
    }
}

void HMIModule::logHmiLedDebug_(uint32_t nowMs)
{
    if ((uint32_t)(nowMs - lastHmiLedDebugMs_) < kHmiLedDebugPeriodMs) return;
    lastHmiLedDebugMs_ = nowMs;

    const HmiLedDisplayState current = ws2812StatusLed_.currentDisplayState();
    const HmiLedDisplayState target = ws2812StatusLed_.targetDisplayState();
    DomainSlotStatus domainError{};
    const bool hasDomainError = firstDomainSlotError_(domainError);
    char ioRef[12]{};
    if (hasDomainError && domainError.ioId != IO_ID_INVALID) {
        (void)formatSensorIoRef_(domainError.ioId, ioRef, sizeof(ioRef));
    } else {
        snprintf(ioRef, sizeof(ioRef), "none");
    }
    LOGD("Waveshare HMI LED enabled=%u ready=%u state=%s target=%s transition=%u domain_slot=%u io=%s error=%s block=%u",
         ws2812StatusLed_.isEnabled() ? 1U : 0U,
         ws2812StatusLed_.isReady() ? 1U : 0U,
         hmiLedDisplayStateName_(current),
         hmiLedDisplayStateName_(target),
         ws2812StatusLed_.isTransitionActive() ? 1U : 0U,
         hasDomainError ? (unsigned)domainError.domainSlot : (unsigned)DOMAIN_SLOT_INVALID,
         ioRef,
         hasDomainError ? domainSlotStatusReasonName(domainError.reason) : "",
         hasDomainError && domainError.hasPoolDevice ? (unsigned)domainError.poolMeta.blockReason : 0U);
}

bool HMIModule::ensureFrontLedPanelReady_()
{
    if (!kFrontLedsSupported) return false;
    if (frontLedPanel_.isReady()) return true;
    if (!i2cBus_) return false;

    if (!i2cBus_->beginOk()) {
        i2cBus_->begin(frontLedI2cSda_, frontLedI2cScl_, frontLedI2cFrequencyHz_);
    }
    if (!i2cBus_->beginOk()) return false;
    if (!frontLedPanel_.begin(*i2cBus_)) return false;

    ledMaskValid_ = false;
    LOGI("PCF8574A LED panel ready addr=0x%02X active_low=true",
         (unsigned)Pcf8574LedPanelDriver::Address);
    return true;
}

void HMIModule::applyFrontLedPanelConfig_()
{
    if (!kFrontLedsSupported) return;
    if (!ensureFrontLedPanelReady_()) {
        ledMaskValid_ = false;
        LOGW("PCF8574A LED panel unavailable addr=0x%02X",
             (unsigned)Pcf8574LedPanelDriver::Address);
        return;
    }
    if (!frontLedPanel_.setEnabled(cfgData_.ledsEnabled)) {
        ledMaskValid_ = false;
        LOGW("PCF8574A LED panel enable update failed");
        return;
    }
    ledMaskValid_ = false;
}

void HMIModule::applyLedMask_(bool force)
{
    if (!kFrontLedsSupported) return;
    if (!cfgData_.ledsEnabled) {
        if (frontLedPanel_.isReady()) (void)frontLedPanel_.setEnabled(false);
        ledMaskValid_ = false;
        return;
    }
    if (!ensureFrontLedPanelReady_()) return;
    if (!frontLedPanel_.isEnabled() && !frontLedPanel_.setEnabled(true)) return;

    PoolOperatingConfiguration modes{};
    const bool wifiConnected = wifiSvc_ &&
                               wifiSvc_->isConnected &&
                               wifiSvc_->isConnected(wifiSvc_->ctx);
    (void)readPoolOperatingConfiguration_(modes);
    const bool waterLevelLow = isWaterLevelLow_();
    const bool psiAlarm = isAlarmActive_(AlarmId::PoolPsiLow) || isAlarmActive_(AlarmId::PoolPsiHigh);
    const bool phTankLowAlarm = isAlarmActive_(AlarmId::PoolPhTankLow);
    const bool chlorineTankLowAlarm = isAlarmActive_(AlarmId::PoolChlorineTankLow);
    const bool phPumpRuntimeAlarm = isAlarmActive_(AlarmId::PoolPhPumpMaxUptime);
    const bool chlorinePumpRuntimeAlarm = isAlarmActive_(AlarmId::PoolChlorinePumpMaxUptime);

    uint8_t mask = 0U;
    if (wifiConnected) {
        mask |= (uint8_t)(1U << kLedBitWifiConnected);
    }

    // Direct mapping: ledPage_=1 drives page 1, ledPage_=2 drives page 2.
    const bool page2 = (ledPage_ == 2U);
    if (!page2) mask |= (uint8_t)(1U << kLedBitPageSelect);

    if (!page2) {
        // Page 1:
        // LED3=pH auto, LED4=chlorine auto, LED5=chlorine pump uptime,
        // LED6=pH pump uptime, LED7=chlorine level, LED8=pH level.
        if (modes.phAutoMode) mask |= (uint8_t)(1U << kLedBitModeA);
        if (modes.orpAutoMode) mask |= (uint8_t)(1U << kLedBitModeB);
        if (chlorinePumpRuntimeAlarm) mask |= (uint8_t)(1U << kLedBitAlarmA);
        if (phPumpRuntimeAlarm) mask |= (uint8_t)(1U << kLedBitAlarmB);
        if (chlorineTankLowAlarm) mask |= (uint8_t)(1U << kLedBitAlarmC);
        if (phTankLowAlarm) mask |= (uint8_t)(1U << kLedBitAlarmD);
    } else {
        // Page 2:
        // LED3=automatic regulation, LED4=winter mode, LED5=PSI alarm,
        // LED6=water level alarm, LED7/LED8 unused.
        if (modes.filtrationAutoMode) mask |= (uint8_t)(1U << kLedBitModeA);
        if (poolFrostProtection(modes.operatingMode)) mask |= (uint8_t)(1U << kLedBitModeB);
        if (psiAlarm) mask |= (uint8_t)(1U << kLedBitAlarmA);
        if (waterLevelLow) mask |= (uint8_t)(1U << kLedBitAlarmB);
    }

    if (!force && ledMaskValid_ && ledMaskLast_ == mask) return;
    if (frontLedPanel_.writeLogicalMask(mask)) {
        ledMaskLast_ = mask;
        ledMaskValid_ = true;
    }
}

bool HMIModule::refreshCurrentModule_()
{
#if !FLOW_HMI_CONFIG_MENU_ENABLED
    return false;
#else
    if (!configMenuReady_) return false;
    const uint8_t prevPage = menu_.pageIndex();
    if (!menu_.refreshCurrent()) return false;
    while (menu_.pageIndex() < prevPage && menu_.nextPage()) {
    }
    return true;
#endif
}

bool HMIModule::ensureConfigMenuReady_()
{
#if FLOW_HMI_CONFIG_MENU_ENABLED
    if (configMenuReady_) return true;
    if (!cfgSvc_) return false;

    const bool okMenu = menu_.begin(cfgSvc_);
    if (!okMenu) {
        LOGE("Config menu init failed free_heap=%u", (unsigned)xPortGetFreeHeapSize());
        return false;
    }

    menu_.setHints(kHints, (uint8_t)(sizeof(kHints) / sizeof(kHints[0])));
    configMenuReady_ = true;
    LOGI("Config menu ready mode=stateless rows_per_page=%u row_cap=%u module_cap=%u free_heap=%u",
         (unsigned)ConfigMenuModel::RowsPerPage,
         (unsigned)ConfigMenuModel::MaxRows,
         (unsigned)ConfigMenuModel::MaxModules,
         (unsigned)xPortGetFreeHeapSize());
    return true;
#else
    return false;
#endif
}

void HMIModule::onEvent_(const Event& e)
{
    if (e.id == EventId::DataChanged && e.payload && e.len >= sizeof(DataChangedPayload)) {
        pendingDataKeys_.mark(static_cast<const DataChangedPayload*>(e.payload)->id);
        return;
    }
    handleEvent_(e);
}

void HMIModule::handleEvent_(const Event& e)
{
    bool ledDirty = false;
    uint32_t homePublishMask = 0U;

    if (e.id == EventId::ConfigChanged && e.payload && e.len >= sizeof(ConfigChangedPayload)) {
        const ConfigChangedPayload* p = static_cast<const ConfigChangedPayload*>(e.payload);
#if FLOW_HMI_CONFIG_MENU_ENABLED
        if (configMenuReady_) {

            if (configMenuActive_) {
                viewDirty_ = true;
            }
        }
#endif
        const bool poolLogicChangedByName =
            p->module[0] && strncmp(p->module, "poollogic/", 10) == 0;
        const bool poolLogicBindingsChanged =
            strcmp(p->module, kPoolLogicSensorsModule) == 0 ||
            strcmp(p->module, kPoolLogicDeviceModule) == 0;
        if (p->moduleId == (uint8_t)ConfigModuleId::PoolLogic && !poolLogicChangedByName) {
            LOGW("HMI ignored non-branched PoolLogic config module=%s key=%s",
                 p->module[0] ? p->module : "<empty>",
                 p->nvsKey[0] ? p->nvsKey : "<none>");
        }
        if (poolLogicBindingsChanged) {
            homeBindingsRefreshPending_ = true;
        }
        if (poolLogicChangedByName) {
            ledDirty = true;
            homePublishMask |= kHomePublishAll;
        }
        if (p->module[0] && strncmp(p->module, kHmiModulePrefix, strlen(kHmiModulePrefix)) == 0) {
            if (strcmp(p->nvsKey, NvsKeys::Hmi::NextionHomeSkin) == 0) {
                nextionSkinPending_ = true;
            }
            if (strcmp(p->nvsKey, NvsKeys::Hmi::NextionSleepTimeout) == 0) {
                nextionSleepPending_ = true;
                lastNextionSleepAttemptMs_ = 0U;
            }
            if (strcmp(p->nvsKey, NvsKeys::Hmi::NextionMotionIoId) == 0) {
                nextionMotionInputReady_ = false;
                nextionMotionActiveLast_ = false;
                nextionMotionReadErrorLogged_ = false;
                lastNextionMotionWakeAttemptMs_ = 0U;
            }
            applyOutputConfig_();
            applyFrontLedPanelConfig_();
            ledDirty = cfgData_.ledsEnabled;
            homePublishMask |= kHomePublishAll;
        }
        if ((p->module[0] && strcmp(p->module, "mqtt") == 0) ||
            strcmp(p->nvsKey, NvsKeys::Mqtt::Enabled) == 0) {
            homePublishMask |= kHomePublishStateBits;
        }
        if ((p->module[0] && (strcmp(p->module, "wifi") == 0 || strcmp(p->module, "ethernet") == 0))) {
            refreshNetworkExpectations_();
        }
        if ((p->moduleId == (uint8_t)ConfigModuleId::System &&
             strcmp(p->nvsKey, NvsKeys::System::Language) == 0) ||
            (strcmp(p->module, "system") == 0 &&
             strcmp(p->nvsKey, NvsKeys::System::Language) == 0)) {
            refreshLocale_();
            markAlarmViewDirty_();
        }
    } else if (e.id == EventId::DataChanged && e.payload && e.len >= sizeof(DataChangedPayload)) {
        const DataChangedPayload* p = static_cast<const DataChangedPayload*>(e.payload);
        if (p->id == DATAKEY_NETWORK_READY || p->id == DATAKEY_NETWORK_IP || p->id == DATAKEY_MQTT_READY) {
            ledDirty = true;
            homePublishMask |= kHomePublishStateBits;
        } else if (p->id == DATAKEY_TIME_READY) {
            homePublishMask |= kHomePublishTime | kHomePublishDate;
            rtcPushPending_ = true;
            lastRtcPushAttemptMs_ = 0;
        } else if (p->id >= DATAKEY_IO_BASE &&
                   p->id < (DataKey)(DATAKEY_IO_BASE + IO_MAX_ENDPOINTS)) {
            ledDirty = true;
            homePublishMask |= kHomePublishWaterTemp |
                               kHomePublishAirTemp |
                               kHomePublishPh |
                               kHomePublishOrp |
                               kHomePublishPhGauge |
                               kHomePublishOrpGauge |
                               kHomePublishAnimFields |
                               kHomePublishAlarmBits;
        } else if (p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + filtrationDeviceSlot_) ||
                   p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + swgDeviceSlot_) ||
                   p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + phPumpDeviceSlot_) ||
                   p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + orpPumpDeviceSlot_) ||
                   p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + robotDeviceSlot_) ||
                   p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + lightsDeviceSlot_) ||
                   p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + heaterDeviceSlot_) ||
                   p->id == (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + fillingDeviceSlot_)) {
            homePublishMask |= kHomePublishStateBits;
        }
    } else if ((e.id == EventId::AlarmRaised || e.id == EventId::AlarmCleared) &&
               e.payload &&
               e.len >= sizeof(AlarmPayload)) {
        const AlarmPayload* p = static_cast<const AlarmPayload*>(e.payload);
        const AlarmId id = (AlarmId)p->alarmId;
        markAlarmViewDirty_();
        if (id == AlarmId::PoolPhTankLow ||
            id == AlarmId::PoolChlorineTankLow ||
            id == AlarmId::PoolPhPumpMaxUptime ||
            id == AlarmId::PoolChlorinePumpMaxUptime ||
            id == AlarmId::PoolWaterLevelLow ||
            id == AlarmId::PoolPsiLow ||
            id == AlarmId::PoolPsiHigh) {
            ledDirty = true;
            homePublishMask |= kHomePublishAlarmBits;
        }
    }

    if (ledDirty) {
        applyLedMask_();
    }
    queueHomePublish_(homePublishMask);
}

void HMIModule::activateHomePage_()
{
    nextionSleepPending_ = true;
    animTelemetryEnabled_ = false;  // Each page load must renegotiate.
    homePageVisible_ = true;
    menuSessionActive_ = false;
    menuPageVisible_ = false;
    alarmPageActive_ = false;
    configMenuActive_ = false;
    viewDirty_ = false;
    resetClockPublishStamps_();
    queueHomePublish_(kHomePublishAll);
}

void HMIModule::handleDriverEvent_(const HmiEvent& e)
{
    if (e.type == HmiEventType::Home || e.type == HmiEventType::Page ||
        e.type == HmiEventType::ConfigEnter || e.type == HmiEventType::ConfigExit) {
        if (observedDisplayPage_ != e.pageId) {
            forceSelectedRole_ = forceSelectedSlot_ = 0xFFU;
            forceReply_[0] = 0;
        }
        observedDisplayPage_ = e.pageId;
    }
    if (e.type == HmiEventType::DisplaySleep ||
        e.type == HmiEventType::DisplayWake ||
        e.type == HmiEventType::Home ||
        e.type == HmiEventType::Page ||
        e.type == HmiEventType::ConfigEnter ||
        e.type == HmiEventType::ConfigExit ||
        e.type == HmiEventType::Command) {
        LOGD("HMI event type=%s page=%u row=%u val=%u ctx=%lu home=%d cfg=%d alarm=%d",
             hmiEventTypeName_(e.type),
             (unsigned)e.pageId,
             (unsigned)e.row,
             (unsigned)e.value,
             (unsigned long)e.contextRef,
             homePageVisible_ ? 1 : 0,
             configMenuActive_ ? 1 : 0,
             alarmPageActive_ ? 1 : 0);
    }

    const bool configInputEvent = e.type == HmiEventType::Back ||
                                  e.type == HmiEventType::Validate ||
                                  e.type == HmiEventType::NextPage ||
                                  e.type == HmiEventType::PrevPage ||
                                  e.type == HmiEventType::RowActivate ||
                                  e.type == HmiEventType::RowToggle ||
                                  e.type == HmiEventType::RowCycle ||
                                  e.type == HmiEventType::RowSetText ||
                                  e.type == HmiEventType::RowSetSlider ||
                                  e.type == HmiEventType::RowEdit;

    if (e.type == HmiEventType::Command) {
        // Status requests are opt-in and read-only; older TFTs never receive
        // the new text field. The popup must be active before executing a lease.
        if (e.command == HmiCommandId::HomeForceStatus) {
            publishForceStatus_(e.value);
            return;
        }
        if (e.command == HmiCommandId::HomeForceRequest) {
            (void)executeForceRequest_(e.value);
            return;
        }
        if (e.command == HmiCommandId::CalibrationStatus) {
            publishCalibration_(e.value, false);
            return;
        }
        if (e.command == HmiCommandId::CalibrationRequest) {
            executeCalibrationRequest_(e.value, e.text);
            return;
        }
        if (e.command == HmiCommandId::HomeAnimCapabilities) {
            // Anim Home announces opt-in after PAGE=HOME. Origin does not.
            animTelemetryEnabled_ = (e.value == 1U);
            if (animTelemetryEnabled_) queueHomePublish_(kHomePublishAnimFields);
            LOGI("HMI Anim telemetry %s", animTelemetryEnabled_ ? "enabled" : "disabled");
            return;
        }
        if (e.command == HmiCommandId::HomeSyncRequest &&
            driver_ == static_cast<IHmiDriver*>(&nextion_) &&
            nextionHomeRecovery_.pending()) {
            const bool motion = nextionHomeRecovery_.motion();
            LOGI("HMI Nextion %s Home confirmed by physical pageHome load after attempts=%u",
                 motion ? "PIR" : "boot", (unsigned)nextionHomeRecovery_.attempts());
            nextionHomeRecovery_.reset();
            // A physical HomeSync is authoritative even when the preceding
            // PAGE notification was lost during a synchronous UART read.
            if (motion) {
                observedDisplayPage_ = 0U;
                activateHomePage_();
            } else if (!homePageVisible_ && !configMenuActive_ && !alarmPageActive_) {
                homePageVisible_ = true;
                resetClockPublishStamps_();
                queueHomePublish_(kHomePublishAll);
            }
        }
        if (e.command == HmiCommandId::HomeConfigOpen) {
            return;
        }
        LOGI("HMI touch command received command=%u value=%u",
             (unsigned)e.command, (unsigned)e.value);
        const bool ok = executeHmiCommand_(e.command, e.value);
        if (ok) setHomeErrorMessage_("", true);
        else LOGW("HMI touch command rejected command=%u value=%u",
                  (unsigned)e.command, (unsigned)e.value);
        return;
    }

    if (e.type == HmiEventType::DisplaySleep) {
        LOGI("HMI display reported sleep");
        return;
    }
    if (e.type == HmiEventType::DisplayWake) {
        LOGI("HMI display reported wake");
        if (alarmPageActive_ || configMenuActive_) {
            viewDirty_ = true;
        } else if (homePageVisible_) {
            resetClockPublishStamps_();
            queueHomePublish_(kHomePublishAll);
        }
        return;
    }

    if (e.type == HmiEventType::Home) {
        activateHomePage_();
        LOGI("HMI home page active (event Home)");
    } else if (e.type == HmiEventType::Page) {
        homePageVisible_ = false;
        if (e.pageId == NextionPagePolicy::FunctionsPage35V7) {
            queueHomePublish_(kHomePublishStateBits);
        }
        LOGI("HMI page changed page=%u alarm=%d config=%d",
             (unsigned)e.pageId,
             isAlarmPageId_(e.pageId) ? 1 : 0,
             isConfigPageCode_(e.pageId) ? 1 : 0);
        if (isAlarmPageId_(e.pageId)) {
            alarmPageActive_ = true;
            menuPageVisible_ = false;
            configMenuActive_ = false;
            menuSessionActive_ = false;
            viewDirty_ = true;
            return;
        }
        alarmPageActive_ = false;
        if (!isConfigPageCode_(e.pageId)) {
            menuPageVisible_ = false;
            configMenuActive_ = false;
        }
    }

    if (e.type == HmiEventType::ConfigEnter) {
        LOGI("HMI config enter page=%u ctx=%lu", (unsigned)e.pageId, (unsigned long)e.contextRef);
        if (isAlarmPageId_(e.pageId)) {
            menuSessionActive_ = false;
            menuPageVisible_ = false;
            alarmPageActive_ = true;
            configMenuActive_ = false;
            homePageVisible_ = false;
            viewDirty_ = true;
            return;
        }
        menuSessionActive_ = true;
        menuPageVisible_ = true;
        alarmPageActive_ = false;
        homePageVisible_ = false;
        if (e.contextRef != 0U && restoreConfigContext_(e.contextRef)) {
            configMenuActive_ = true;
            viewDirty_ = true;
            return;
        }
        (void)openConfigHome_();
        return;
    }

    if (e.type == HmiEventType::ConfigExit) {
        LOGI("HMI config exit page=%u", (unsigned)e.pageId);
        if (alarmPageActive_) {
            alarmPageActive_ = false;
            viewDirty_ = false;
            if (isHomePageCode_(e.pageId)) {
                homePageVisible_ = true;
                resetClockPublishStamps_();
                queueHomePublish_(kHomePublishAll);
            }
            return;
        }
        menuPageVisible_ = false;
        configMenuActive_ = false;
        viewDirty_ = false;
        homePageVisible_ = false;
        if (e.pageId == 0xFFU) {
            // Explicit NAV exit: end menu session.
            menuSessionActive_ = false;
        } else if (isHomePageCode_(e.pageId)) {
            menuSessionActive_ = false;
            homePageVisible_ = true;
            resetClockPublishStamps_();
            queueHomePublish_(kHomePublishAll);
        } else {
            // Leaving Config to keyboard/overlay keeps session alive but hides menu refresh.
            menuSessionActive_ = true;
        }
        return;
    }

    if (alarmPageActive_) {
        switch (e.type) {
            case HmiEventType::NextPage:
                (void)nextAlarmPage_();
                return;
            case HmiEventType::PrevPage:
                (void)prevAlarmPage_();
                return;
            case HmiEventType::RowActivate:
                (void)resetAlarmRow_(e.row);
                return;
            default:
                return;
        }
    }

#if !FLOW_HMI_CONFIG_MENU_ENABLED
    {
        if (e.type == HmiEventType::NextPage) {
            ledPage_ = 2U;
            applyLedMask_(true);
        } else if (e.type == HmiEventType::PrevPage ||
                   e.type == HmiEventType::Home ||
                   e.type == HmiEventType::Back) {
            ledPage_ = 1U;
            applyLedMask_(true);
        }
        return;
    }
#else
    if (!configMenuActive_) {
        if (configInputEvent) {
            bool restored = false;
            if (e.contextRef != 0U) {
                restored = restoreConfigContext_(e.contextRef);
            }
            if (!restored && menuSessionActive_) {
                restored = ensureConfigMenuReady_();
                if (restored) {
                    LOGI("HMI config event resumed active session type=%u row=%u",
                         (unsigned)e.type,
                         (unsigned)e.row);
                }
            }
            if (restored) {
                configMenuActive_ = true;
                menuPageVisible_ = true;
                homePageVisible_ = false;
            } else {
                LOGW("HMI config event ignored inactive type=%u row=%u value=%u session=%d ctxRef=%lu",
                     (unsigned)e.type,
                     (unsigned)e.row,
                     (unsigned)e.value,
                     menuSessionActive_ ? 1 : 0,
                     (unsigned long)e.contextRef);
            }
        }
        if (configMenuActive_) {
            LOGI("HMI config event restored inactive menu type=%u row=%u value=%u",
                 (unsigned)e.type,
                 (unsigned)e.row,
                 (unsigned)e.value);
        } else {
        if (e.type == HmiEventType::NextPage) {
            ledPage_ = 2U;
            applyLedMask_(true);
        } else if (e.type == HmiEventType::PrevPage ||
                   e.type == HmiEventType::Home ||
                   e.type == HmiEventType::Back) {
            ledPage_ = 1U;
            applyLedMask_(true);
        }
        return;
        }
    }

    if (configInputEvent) {
        LOGI("HMI config event received type=%u row=%u value=%u",
             (unsigned)e.type,
             (unsigned)e.row,
             (unsigned)e.value);
    }

    bool changed = false;
    switch (e.type) {
        case HmiEventType::Home:
            changed = menu_.home();
            break;
        case HmiEventType::Back:
            if (menu_.isHome()) {
                configMenuActive_ = false;
                viewDirty_ = false;
                return;
            }
            changed = menu_.back();
            break;
        case HmiEventType::Validate: {
            char ack[96]{};
            changed = menu_.validate(ack, sizeof(ack));
            if (!changed) {
                LOGW("Validate failed");
            }
            break;
        }
        case HmiEventType::NextPage:
            changed = menu_.nextPage();
            break;
        case HmiEventType::PrevPage:
            changed = menu_.prevPage();
            break;
        case HmiEventType::RowActivate: {
            // A folder opens its children; a leaf module opens its values.
            // There is no longer a visible arrow button for leaf editing.
            changed = menu_.enterRow(e.row);
            if (!changed) changed = menu_.editRow(e.row);
            if (!changed) {
                ConfigMenuView view{};
                menu_.buildView(view);
                if (e.row < ConfigMenuModel::RowsPerPage && view.rows[e.row].visible) {
                    const ConfigMenuWidget widget = view.rows[e.row].widget;
                    if (widget == ConfigMenuWidget::Switch) changed = menu_.toggleSwitch(e.row);
                    else if (widget == ConfigMenuWidget::Select) changed = menu_.cycleSelect(e.row, 1);
                }
            }
            break;
        }
        case HmiEventType::RowEdit:
            changed = menu_.editRow(e.row);
            break;
        case HmiEventType::RowToggle:
            changed = menu_.toggleSwitch(e.row);
            break;
        case HmiEventType::RowCycle:
            changed = menu_.cycleSelect(e.row, e.direction);
            break;
        case HmiEventType::RowSetText:
            changed = menu_.setText(e.row, e.text);
            if (!changed && strchr(e.text, ',') != nullptr) {
                char normalized[sizeof(e.text)]{};
                size_t p = 0U;
                while (p + 1U < sizeof(normalized) && e.text[p] != '\0') {
                    normalized[p] = (e.text[p] == ',') ? '.' : e.text[p];
                    ++p;
                }
                normalized[p] = '\0';
                changed = menu_.setText(e.row, normalized);
            }
            if (!changed) {
                ConfigMenuView view{};
                menu_.buildView(view);
                if (e.row < ConfigMenuModel::RowsPerPage && view.rows[e.row].visible) {
                    const ConfigMenuRowView& rv = view.rows[e.row];
                    LOGW("Config RowSetText rejected row=%u key=%s editType=%u value='%s' text='%s'",
                         (unsigned)e.row,
                         rv.key,
                         (unsigned)rv.editType,
                         rv.value,
                         e.text);
                } else {
                    LOGW("Config RowSetText rejected row=%u text='%s' (row not visible)",
                         (unsigned)e.row,
                         e.text);
                }
            }
            break;
        case HmiEventType::RowSetSlider:
            changed = menu_.setSlider(e.row, e.sliderValue);
            break;
        case HmiEventType::ConfigEnter:
        case HmiEventType::ConfigExit:
            break;
        case HmiEventType::None:
        default:
            break;
    }

    if (changed || configInputEvent) {
        viewDirty_ = true;
    }
    if (configInputEvent) {
        LOGI("HMI config event handled type=%u row=%u changed=%d dirty=%d",
             (unsigned)e.type,
             (unsigned)e.row,
             changed ? 1 : 0,
             viewDirty_ ? 1 : 0);
    }
#endif
}

void HMIModule::setHomeErrorMessage_(const char* message, bool forceStateRefresh)
{
    interlockNoticeActive_ = false;
    const char* src = (message && message[0] != '\0') ? message : "";
    char next[sizeof(homeErrorMessage_)]{};
    snprintf(next, sizeof(next), "%s", src);

    if (strncmp(homeErrorMessage_, next, sizeof(homeErrorMessage_)) != 0) {
        snprintf(homeErrorMessage_, sizeof(homeErrorMessage_), "%s", next);
    }

    uint32_t mask = kHomePublishErrorMessage;
    if (forceStateRefresh) mask |= kHomePublishStateBits;
    queueHomePublish_(mask);
}

void HMIModule::reportCommandError_(const char* operation, const char* reply)
{
    char code[40]{};
    char where[48]{};
    const bool haveCode = extractJsonStringField_(reply, "code", code, sizeof(code));
    const bool haveWhere = extractJsonStringField_(reply, "where", where, sizeof(where));

    char message[sizeof(homeErrorMessage_)]{};
    PoolRefusalDetail refusal;
    const bool explained = readPoolRefusalReply(reply, refusal);
    if (explained) {
        hmiRefusalText(refusal, message, sizeof(message));
    } else if (haveCode && haveWhere) {
        snprintf(message, sizeof(message), "%s (%s)", code, where);
    } else if (haveCode) {
        snprintf(message, sizeof(message), "%s", code);
    } else if (operation && operation[0] != '\0') {
        snprintf(message, sizeof(message), "%s failed", operation);
    } else {
        snprintf(message, sizeof(message), "Command failed");
    }

    setHomeErrorMessage_(message, true);
    if (explained || (haveCode && strcmp(code, errorCodeStr(ErrorCode::InterlockBlocked)) == 0)) {
        interlockNoticeAtMs_ = millis();
        interlockNoticeActive_ = true;
    }
}

bool HMIModule::resolveTreatmentDevice_(uint8_t& slot, bool& electrolysis) const
{
    const auto* svc = services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr;
    PoolCharacteristics characteristics{};
    PoolDeviceAssignments assignments{};
    if (!svc || !svc->getCharacteristics || !svc->getDeviceAssignments ||
        !svc->getCharacteristics(svc->ctx, &characteristics) || !characteristics.available ||
        !svc->getDeviceAssignments(svc->ctx, &assignments)) return false;
    switch (characteristics.disinfectionMethod) {
        case PoolDisinfectionMethod::SaltElectrolysis:
            electrolysis = true;
            slot = assignments.chlorineGenerator;
            break;
        case PoolDisinfectionMethod::ChlorineBromine:
        case PoolDisinfectionMethod::ActiveOxygen:
            electrolysis = false;
            slot = assignments.disinfectionPump;
            break;
        default: return false;
    }
    return slot != UINT8_MAX;
}

uint8_t HMIModule::resolveForceDevice_(uint8_t role) const
{
    const auto* svc = services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr;
    PoolDeviceAssignments a{};
    if (!svc || !svc->getDeviceAssignments || !svc->getDeviceAssignments(svc->ctx, &a)) return UINT8_MAX;
    switch (role) {
        case HmiForceProtocol::Filtration: return a.filtration;
        case HmiForceProtocol::Ph: return a.phPump;
        case HmiForceProtocol::Treatment: {
            uint8_t slot = UINT8_MAX; bool electrolysis = false;
            return resolveTreatmentDevice_(slot, electrolysis) ? slot : UINT8_MAX;
        }
        case HmiForceProtocol::Robot: return a.robot;
        case HmiForceProtocol::Filling: return a.filling;
        case HmiForceProtocol::Heater: return a.heater;
        default: return UINT8_MAX;
    }
}

void HMIModule::publishForceStatus_(uint8_t role)
{
    if (!driver_ || !driverReady_) return;
    const auto* pool = services_ ? services_->get<PoolDeviceService>(ServiceId::PoolDevice) : nullptr;
    char text[32]{}; // Existing UDP HomeText payload capacity.
    char action = '?';
    if (role == HmiForceProtocol::Summary) {
        if (!homePageVisible_) return;
        uint32_t remaining = UINT32_MAX;
        unsigned count = 0;
        uint16_t seen = 0;
        for (uint8_t r = 0; pool && pool->meta && r < HmiForceProtocol::Count; ++r) {
            const uint8_t slot = resolveForceDevice_(r);
            if (slot >= POOL_DEVICE_MAX || (seen & (uint16_t(1) << slot))) continue;
            seen |= uint16_t(1) << slot;
            PoolDeviceSvcMeta meta{};
            if (pool->meta(pool->ctx, slot, &meta) != POOLDEV_SVC_OK) continue;
            if (meta.control.mode == ActuatorControlMode::Forced) {
                ++count;
                if (meta.control.remainingSec < remaining) remaining = meta.control.remainingSec;
            }
        }
        if (count) snprintf(text, sizeof(text), "Forcage %u - %lu:%02lu", count,
            (unsigned long)(remaining / 60U), (unsigned long)(remaining % 60U));
    } else {
        if (observedDisplayPage_ != HmiForceProtocol::Page || role >= HmiForceProtocol::Count) return;
        const uint8_t slot = resolveForceDevice_(role);
        if (forceSelectedRole_ != role) {
            forceSelectedRole_ = role;
            forceSelectedSlot_ = slot;
            forceReply_[0] = 0;
        }
        PoolDeviceSvcMeta meta{};
        if (slot != forceSelectedSlot_) snprintf(text, sizeof(text), "Config modifiee : reouvrir");
        else if (slot >= POOL_DEVICE_MAX || !pool || !pool->meta || pool->meta(pool->ctx, slot, &meta) != POOLDEV_SVC_OK)
            snprintf(text, sizeof(text), "Equipement non configure");
        else if (meta.control.mode == ActuatorControlMode::Forced) {
            action = '=';
            const uint32_t seconds = meta.control.remainingSec;
            uint8_t actual = 0;
            const bool observed = pool->readActualOn && pool->readActualOn(pool->ctx, slot, &actual, nullptr) == POOLDEV_SVC_OK;
            snprintf(text, sizeof(text), "Force %s %lu:%02lu (%s)", meta.control.value ? "ON" : "OFF",
                (unsigned long)(seconds / 60U), (unsigned long)(seconds % 60U), observed ? (actual ? "ON" : "OFF") : "?");
        } else if (meta.control.mode != ActuatorControlMode::Guided) {
            action = '=';
            snprintf(text, sizeof(text), "En attente / erreur");
        } else if (forceReply_[0] && uint32_t(millis() - forceReplyAtMs_) < 4000U)
            snprintf(text, sizeof(text), "%s", forceReply_);
        else if (!meta.control.supported) snprintf(text, sizeof(text), "Forcage non compatible");
        else if (!meta.control.available || poolInterlockBlocked(meta.interlockState) || meta.blockReason) {
            PoolRefusalDetail refusal;
            if (pool->overrideRefusal && pool->overrideRefusal(pool->ctx, slot, 1, &refusal) == POOLDEV_SVC_OK &&
                refusal.reason != PoolRefusal::None) hmiRefusalText(refusal, text, sizeof(text));
            else snprintf(text, sizeof(text), "Forcage indisponible");
        }
        else {
            uint8_t actual = 0;
            if (pool->readActualOn && pool->readActualOn(pool->ctx, slot, &actual, nullptr) == POOLDEV_SVC_OK) {
                action = actual ? '-' : '+';
                snprintf(text, sizeof(text), "%s", actual ? "Arreter pendant" : "Demarrer pendant");
            } else snprintf(text, sizeof(text), "Etat indisponible");
        }
    }
    if (role < HmiForceProtocol::Count && action == '?') {
        // The role digit identifies the response; its full text needs the label's room.
        char message[32]{};
        snprintf(message, sizeof(message), "?%u %.28s", unsigned(role), text);
        (void)driver_->publishHomeText(HmiHomeTextField::ForceStatus, message);
    } else if (role < HmiForceProtocol::Count) {
        // Identify the response even if UDP delivers a previous selection late.
        static constexpr const char* labels[] = {"Filtr", "pH", "Trait", "Robot", "Rempl", "PAC"};
        char labelled[32]{};
        snprintf(labelled, sizeof(labelled), "%c%u %s: %.20s", action, unsigned(role), labels[role], text);
        (void)driver_->publishHomeText(HmiHomeTextField::ForceStatus, labelled);
    } else (void)driver_->publishHomeText(HmiHomeTextField::ForceStatus, text);
}

bool HMIModule::executeForceRequest_(uint8_t packed)
{
    uint8_t role = UINT8_MAX;
    uint32_t duration = 0;
    if (observedDisplayPage_ != HmiForceProtocol::Page || !HmiForceProtocol::decode(packed, role, duration) ||
        role != forceSelectedRole_) return false;
    const uint8_t slot = resolveForceDevice_(role);
    if (slot >= POOL_DEVICE_MAX || slot != forceSelectedSlot_ || !cmdSvc_ || !cmdSvc_->execute) return false;
    char args[64]{};
    char reply[384]{};
    const auto* pool = services_ ? services_->get<PoolDeviceService>(ServiceId::PoolDevice) : nullptr;
    PoolDeviceSvcMeta meta{};
    if (!pool || !pool->meta || pool->meta(pool->ctx, slot, &meta) != POOLDEV_SVC_OK) return false;
    const bool stop = (packed & HmiForceProtocol::Stop) != 0;
    if (duration) {
        uint8_t actual = 0;
        if (meta.control.mode != ActuatorControlMode::Guided || !pool->readActualOn ||
            pool->readActualOn(pool->ctx, slot, &actual, nullptr) != POOLDEV_SVC_OK ||
            bool(actual) != stop) {
            publishForceStatus_(role);
            return false;
        }
    }
    const char* command = !duration ? "pooldevice.release" :
        stop ? "pooldevice.override_off" : "pooldevice.override_on";
    if (duration) snprintf(args, sizeof(args), "{\"slot\":%u,\"duration_s\":%lu}", unsigned(slot), (unsigned long)duration);
    else snprintf(args, sizeof(args), "{\"slot\":%u}", unsigned(slot));
    const bool ok = cmdSvc_->execute(cmdSvc_->ctx, command, args, nullptr, systemActor(), reply, sizeof(reply));
    if (!ok) {
        char code[40]{};
        PoolRefusalDetail refusal;
        if (readPoolRefusalReply(reply, refusal)) hmiRefusalText(refusal, forceReply_, sizeof(forceReply_));
        else if (extractJsonStringField_(reply, "code", code, sizeof(code)))
            snprintf(forceReply_, sizeof(forceReply_), "Refus : %.22s", code);
        else snprintf(forceReply_, sizeof(forceReply_), "Forcage refuse");
        forceReplyAtMs_ = millis();
    } else forceReply_[0] = 0;
    LOGI("HMI override slot=%u duration=%lu ok=%u", unsigned(slot), (unsigned long)duration, unsigned(ok));
    publishForceStatus_(role);
    queueHomePublish_(kHomePublishAll);
    return ok;
}

bool HMIModule::resolveCalibrationTarget_(uint8_t sensor, CalibrationTarget& out) const
{
    const IoId ids[] = {phIoId_, orpIoId_, psiIoId_, waterTempIoId_, airTempIoId_};
    if (sensor >= HmiCalibrationProtocol::SensorCount || !ioSvc_ || !ioSvc_->meta ||
        !cfgSvc_ || !cfgSvc_->visitValues) return false;
    out = CalibrationTarget{};
    out.ioId = ids[sensor];
    IoEndpointMeta meta{};
    if (out.ioId < IO_ID_AI_BASE || ioSvc_->meta(ioSvc_->ctx, out.ioId, &meta) != IO_OK ||
        meta.kind != IO_KIND_ANALOG_IN || meta.sourceValue != 0xFFFFU) return false; // Internal values ignore C0/C1.
    const bool secondary = meta.bindingResolution.selection == IOBindingSelection::Secondary;
    // Coefficients follow the port selected at boot, never a pending wiring change.
    if (meta.bindingResolution.selection == IOBindingSelection::None || meta.bindingPort !=
        (secondary ? meta.bindingConfig.secondaryPort : meta.bindingConfig.primaryPort)) return false;
    out.precision = meta.precision;
    const unsigned slot = unsigned(out.ioId - IO_ID_AI_BASE);
    snprintf(out.module, sizeof(out.module), "io/input/a%02u", slot);
    if (secondary) {
        snprintf(out.c0Key, sizeof(out.c0Key), "secondary_c0");
        snprintf(out.c1Key, sizeof(out.c1Key), "secondary_c1");
    } else {
        snprintf(out.c0Key, sizeof(out.c0Key), "a%02u_c0", slot);
        snprintf(out.c1Key, sizeof(out.c1Key), "a%02u_c1", slot);
    }
    const auto read = [this, &out](const char* key, float& value) {
        struct Capture { float value = 0; bool found = false; } capture;
        (void)cfgSvc_->visitValues(cfgSvc_->ctx, out.module, key, [](void* ctx, const char*, const ConfigReadValue& v) {
            if (v.type != ConfigReadValue::Type::Real) return;
            auto* c = static_cast<Capture*>(ctx);
            c->value = float(v.real);
            c->found = isfinite(c->value);
        }, &capture);
        value = capture.value;
        return capture.found;
    };
    return read(out.c0Key, out.active.c0) && read(out.c1Key, out.active.c1) && fabsf(out.active.c0) >= 1e-12f;
}

bool HMIModule::readCalibrationSample_(const CalibrationTarget& target, float& value) const
{
    uint32_t sampledAtMs = 0;
    // Probes are calibrated out of the circulation: read the physical sample, published or not.
    const auto read = ioSvc_->readAnalogRaw ? ioSvc_->readAnalogRaw : ioSvc_->readAnalog;
    if (!read || read(ioSvc_->ctx, target.ioId, &value, &sampledAtMs, nullptr) != IO_OK ||
        !isfinite(value)) return false;
    return !calibrationSettling_ || int32_t(sampledAtMs - calibrationAppliedAtMs_) > 500;
}

void HMIModule::publishCalibrationText_(HmiHomeTextField field, const char* text, bool force)
{
    const uint8_t index = uint8_t(field) - uint8_t(HmiHomeTextField::CalibrationLive);
    if (index >= sizeof(calibrationSent_) / sizeof(calibrationSent_[0])) return;
    if (!force && strcmp(calibrationSent_[index], text) == 0) return;
    if (driver_->publishHomeText(field, text)) snprintf(calibrationSent_[index], sizeof(calibrationSent_[index]), "%s", text);
}

void HMIModule::publishCalibration_(uint8_t sensor, bool force)
{
    using namespace HmiCalibrationProtocol;
    if (!driver_ || !driverReady_ || sensor >= SensorCount) return;
    if (calibration_.sensor() != sensor) { // Controller restarted, or first poll.
        calibration_.reset(sensor);
        calibrationNotice_ = 0;
        force = true;
    }
    // UDP texts are not acknowledged: repeat everything periodically.
    if (calibrationPolls_++ % 4U == 0U) force = true;

    static constexpr const char* units[] = {"pH", "mV", "bar", "°C", "°C"};
    const auto number = [](char* out, size_t len, float value, int decimals) {
        snprintf(out, len, "%.*f", decimals, double(value));
        for (char* c = out; *c; ++c) if (*c == '.') *c = ',';
    };
    const auto pair = [&number](char (&out)[32], HmiCalibrationSession::Coefficients c) {
        char c0[14]{}, c1[14]{};
        number(c0, sizeof(c0), c.c0, 4);
        number(c1, sizeof(c1), c.c1, 4);
        snprintf(out, sizeof(out), "C0 %s  C1 %s", c0, c1);
    };

    CalibrationTarget target{};
    const bool supported = resolveCalibrationTarget_(sensor, target);
    const int decimals = target.precision < 0 ? 0 : (target.precision > 4 ? 4 : int(target.precision));
    float sample = 0;
    const bool live = supported && readCalibrationSample_(target, sample);
    if (live) {
        calibrationSettling_ = false;
        if (calibrationNotice_ == NoValue) calibrationNotice_ = 0;
    }
    const auto result = supported ? calibration_.compute(target.active) : HmiCalibrationSession::Result{};

    char text[32]{};
    char value[16]{};
    if (live) {
        number(value, sizeof(value), sample, decimals);
        snprintf(text, sizeof(text), "%s %s", value, units[sensor]);
    } else snprintf(text, sizeof(text), "--");
    publishCalibrationText_(HmiHomeTextField::CalibrationLive, text, force);
    if (supported) pair(text, target.active); else text[0] = 0;
    publishCalibrationText_(HmiHomeTextField::CalibrationCurrent, text, force);

    uint8_t flags = 0;
    for (uint8_t p = 0; p < (twoPoints(sensor) ? 2U : 1U); ++p) {
        text[0] = 0;
        if (calibration_.hasMeasure(p)) { number(text, sizeof(text), calibration_.shown(p), decimals); flags |= uint8_t(HasMeasure1 << (2U * p)); }
        publishCalibrationText_(p ? HmiHomeTextField::CalibrationMeasure2 : HmiHomeTextField::CalibrationMeasure1, text, force);
        text[0] = 0;
        if (calibration_.hasReference(p)) {
            // Keep a typed reference finer than the displayed sensor precision.
            number(text, sizeof(text), calibration_.reference(p), decimals < 2 ? 2 : decimals);
            flags |= uint8_t(HasReference1 << (2U * p));
        }
        publishCalibrationText_(p ? HmiHomeTextField::CalibrationReference2 : HmiHomeTextField::CalibrationReference1, text, force);
    }
    if (result.valid) { pair(text, result.value); flags |= CanApply; } else text[0] = 0;
    publishCalibrationText_(HmiHomeTextField::CalibrationNew, text, force);

    const uint8_t message = !supported ? uint8_t(Unsupported) : calibrationNotice_ ? calibrationNotice_ :
        !live && !calibration_.hasMeasure(0) ? uint8_t(calibrationSettling_ ? Reading : NoValue) : result.message;
    snprintf(text, sizeof(text), "%u%02u%02u", unsigned(sensor), unsigned(flags), unsigned(message));
    // Always answered: its absence tells the page that the link is down.
    publishCalibrationText_(HmiHomeTextField::CalibrationState, text, true);
}

bool HMIModule::applyCalibration_(const CalibrationTarget& target, HmiCalibrationSession::Coefficients value)
{
    char json[160]{};
    const int n = snprintf(json, sizeof(json), "{\"%s\":{\"%s\":%.9g,\"%s\":%.9g}}", target.module,
                           target.c0Key, double(value.c0), target.c1Key, double(value.c1));
    if (n <= 0 || size_t(n) >= sizeof(json) || !cfgSvc_->applyJson || !cfgSvc_->applyJson(cfgSvc_->ctx, json)) return false;
    // Report success only from the values actually held by the configuration.
    CalibrationTarget stored{};
    return resolveCalibrationTarget_(calibration_.sensor(), stored) && strcmp(stored.c0Key, target.c0Key) == 0 &&
        fabsf(stored.active.c0 - value.c0) <= fabsf(value.c0) * 1e-5f &&
        fabsf(stored.active.c1 - value.c1) <= fabsf(value.c1) * 1e-5f + 1e-6f;
}

void HMIModule::executeCalibrationRequest_(uint8_t packed, const char* text)
{
    using namespace HmiCalibrationProtocol;
    uint8_t operation = 0, sensor = 0;
    if (!decode(packed, operation, sensor)) return;
    if (operation == Reset || calibration_.sensor() != sensor) {
        // A stale action for another probe only resynchronizes the page.
        calibration_.reset(sensor);
        calibrationNotice_ = 0;
        publishCalibration_(sensor, true);
        return;
    }
    CalibrationTarget target{};
    if (resolveCalibrationTarget_(sensor, target)) {
        calibrationNotice_ = 0;
        float value = 0;
        if (operation == Measure1 || operation == Measure2) {
            if (!readCalibrationSample_(target, value) ||
                !calibration_.measure(operation - Measure1, value, target.active)) calibrationNotice_ = calibrationSettling_ ? 0 : NoValue;
        } else if (operation == Reference1 || operation == Reference2) {
            if (HmiCalibrationSession::parse(text, value)) (void)calibration_.reference(operation - Reference1, value);
        } else if (operation == Apply) {
            const auto result = calibration_.compute(target.active);
            if (result.valid) {
                const bool ok = applyCalibration_(target, result.value);
                LOGI("HMI calibration sensor=%u %s c0=%.6f->%.6f c1=%.6f->%.6f ok=%u", unsigned(sensor), target.module,
                     double(target.active.c0), double(result.value.c0), double(target.active.c1), double(result.value.c1), unsigned(ok));
                if (ok) {
                    calibration_.reset(sensor);
                    calibrationSettling_ = true;
                    calibrationAppliedAtMs_ = millis();
                }
                calibrationNotice_ = ok ? Applied : ApplyFailed;
            }
        }
    }
    publishCalibration_(sensor, true);
}

bool HMIModule::executeHmiCommand_(HmiCommandId command, uint8_t value)
{
    bool current = false;

    switch (command) {
        case HmiCommandId::HomeSyncRequest:
            nextionSleepPending_ = true;
            lastNextionSleepAttemptMs_ = 0U;
            queueHomePublish_(kHomePublishAll);
            return true;

        case HmiCommandId::HomeConfigOpen:
            // Nextion owns visual navigation. The config menu is opened only
            // when pageCfgMenu announces itself with the PAGE frame.
            return true;

        case HmiCommandId::HomeFiltrationSet:
            return executeCommandBool_("poollogic.filtration.write", value != 0U);

        case HmiCommandId::HomeOperatingModeSet:
            return poolModeValid(value) && executePoolOperatingMode_(static_cast<PoolOperatingMode>(value));

        case HmiCommandId::HomePhPumpSet:
            return executeCommandBool_("poollogic.ph_pump.write", value != 0U);

        case HmiCommandId::HomeOrpPumpSet: {
            uint8_t slot = UINT8_MAX;
            bool electrolysis = false;
            if (!resolveTreatmentDevice_(slot, electrolysis)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executeCommandBool_(electrolysis ? "poollogic.swg.write" : "poollogic.dis_pump.write", value != 0U);
        }

        case HmiCommandId::HomePhPumpToggle:
            if (!readPoolDeviceActualOn_(phPumpDeviceSlot_, current)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executeCommandBool_("poollogic.ph_pump.write", !current);

        case HmiCommandId::HomeOrpPumpToggle: {
            uint8_t slot = UINT8_MAX;
            bool electrolysis = false;
            if (!resolveTreatmentDevice_(slot, electrolysis) ||
                !readPoolDeviceActualOn_(slot, current)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executeCommandBool_(electrolysis ? "poollogic.swg.write" : "poollogic.dis_pump.write", !current);
        }

        case HmiCommandId::HomeFiltrationToggle:
            if (!readPoolDeviceActualOn_(filtrationDeviceSlot_, current)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executeCommandBool_("poollogic.filtration.write", !current);

        case HmiCommandId::HomeOperatingModeCycle: {
            PoolOperatingConfiguration config;
            if (!readPoolOperatingConfiguration_(config)) return false;
            const auto next = static_cast<PoolOperatingMode>((uint8_t(config.operatingMode) + 1U) % 3U);
            return executePoolOperatingMode_(next);
        }
        case HmiCommandId::HomeWinterModeSelect:
            return executePoolOperatingMode_(PoolOperatingMode::Winter);

        case HmiCommandId::HomeLightsToggle:
            if (!readPoolDeviceActualOn_(lightsDeviceSlot_, current)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executePoolDeviceWrite_(lightsDeviceSlot_, !current);

        case HmiCommandId::HomeRobotToggle:
            if (!readPoolDeviceActualOn_(robotDeviceSlot_, current)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executeCommandBool_("poollogic.robot.write", !current);

        case HmiCommandId::HomeFillingToggle:
            if (!readPoolDeviceActualOn_(fillingDeviceSlot_, current)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executeCommandBool_("poollogic.fill_pump.write", !current);

        case HmiCommandId::HomeAnimCapabilities:
        case HmiCommandId::HomeForceStatus:
        case HmiCommandId::HomeForceRequest:
        case HmiCommandId::CalibrationStatus:
        case HmiCommandId::CalibrationRequest:
            return true;

        case HmiCommandId::HomeHeaterToggle:
            if (!readPoolDeviceActualOn_(heaterDeviceSlot_, current)) {
                setHomeErrorMessage_("ReadStateFailed", true);
                return false;
            }
            return executeCommandBool_("poollogic.heater.write", !current);

        case HmiCommandId::DisplayWifiFactoryReset:
            setHomeErrorMessage_("DisplayOnly", true);
            return true;

        case HmiCommandId::None:
        default:
            setHomeErrorMessage_("UnknownCmd", true);
            return false;
    }
}

bool HMIModule::executeCommandBool_(const char* cmdName, bool value)
{
    if (!cmdName || cmdName[0] == '\0') return false;
    if (!cmdSvc_ || !cmdSvc_->execute) {
        LOGW("HMI command service unavailable cmd=%s", cmdName);
        setHomeErrorMessage_("CmdServiceUnavailable", true);
        return false;
    }

    char args[32]{};
    char reply[384]{};
    snprintf(args, sizeof(args), "{\"value\":%s}", value ? "true" : "false");

    const bool ok = cmdSvc_->execute(cmdSvc_->ctx, cmdName, args, nullptr, systemActor(), reply, sizeof(reply));
    if (!ok) {
        LOGW("HMI command failed cmd=%s args=%s reply=%s",
             cmdName,
             args,
             reply[0] ? reply : "{}");
        reportCommandError_(cmdName, reply[0] ? reply : nullptr);
        return false;
    }

    LOGI("HMI command ok cmd=%s args=%s", cmdName, args);
    queueHomePublish_(kHomePublishAll);
    return true;
}

bool HMIModule::executePoolDeviceWrite_(uint8_t slot, bool value)
{
    if (!cmdSvc_ || !cmdSvc_->execute) {
        LOGW("HMI command service unavailable cmd=pooldevice.write");
        setHomeErrorMessage_("CmdServiceUnavailable", true);
        return false;
    }

    char args[40]{};
    char reply[384]{};
    snprintf(args, sizeof(args), "{\"slot\":%u,\"value\":%s}", (unsigned)slot, value ? "true" : "false");

    const bool ok = cmdSvc_->execute(cmdSvc_->ctx, "pooldevice.write", args, nullptr, systemActor(), reply, sizeof(reply));
    if (!ok) {
        LOGW("HMI command failed cmd=pooldevice.write args=%s reply=%s",
             args,
             reply[0] ? reply : "{}");
        reportCommandError_("pooldevice.write", reply[0] ? reply : nullptr);
        return false;
    }

    LOGI("HMI command ok cmd=pooldevice.write args=%s", args);
    queueHomePublish_(kHomePublishAll);
    return true;
}

bool HMIModule::executePoolOperatingMode_(PoolOperatingMode mode)
{
    if (!cmdSvc_ || !cmdSvc_->execute) return false;
    char args[32], reply[192];
    snprintf(args, sizeof(args), "{\"value\":%u}", unsigned(mode));
    const bool ok = cmdSvc_->execute(cmdSvc_->ctx, "poollogic.operating_mode.set", nullptr, args,
        systemActor(), reply, sizeof(reply));
    if (!ok) reportCommandError_("poollogic.operating_mode.set", reply);
    else queueHomePublish_(kHomePublishAll);
    return ok;
}

uint32_t HMIModule::cacheCurrentConfigContext_()
{
#if !FLOW_HMI_CONFIG_MENU_ENABLED
    return 0U;
#else
    uint32_t token = nextConfigContextToken_++;
    if (token == 0U) {
        token = 1U;
        nextConfigContextToken_ = 2U;
    }
    activeConfigContextToken_ = token;
    return token;
#endif
}

bool HMIModule::restoreConfigContext_(uint32_t token)
{
#if !FLOW_HMI_CONFIG_MENU_ENABLED
    (void)token;
    return false;
#else
    if (token == 0U) return false;
    if (token != activeConfigContextToken_) return false;
    if (!ensureConfigMenuReady_()) return false;
    LOGI("HMI resumed config context token=%lu mode=%s page=%u module='%s'",
         (unsigned long)token,
         menu_.isEditing() ? "edit" : "browse",
         (unsigned)(menu_.pageIndex() + 1U),
         menu_.currentModule());
    return true;
#endif
}

void HMIModule::refreshLocale_()
{
    const char* nextLang = "fr";
    uint32_t nextGeneration = localeGenerationSeen_;
    if (localeSvc_ && localeSvc_->language) {
        const char* svcLang = localeSvc_->language(localeSvc_->ctx);
        if (svcLang && runtimeUiIsEnglishLang(svcLang)) {
            nextLang = "en";
        }
    }
    if (localeSvc_ && localeSvc_->generation) {
        nextGeneration = localeSvc_->generation(localeSvc_->ctx);
    }

    const bool changed = strncmp(localeLang_, nextLang, sizeof(localeLang_)) != 0;
    if (changed) {
        snprintf(localeLang_, sizeof(localeLang_), "%s", nextLang);
    }
    if (changed || nextGeneration != localeGenerationSeen_) {
        localeGenerationSeen_ = nextGeneration;
        markAlarmViewDirty_();
    }
}

void HMIModule::markAlarmViewDirty_()
{
    if (alarmPageActive_) {
        viewDirty_ = true;
    }
}

uint8_t HMIModule::collectAlarmIds_(AlarmId* out, uint8_t max) const
{
    if (!out || max == 0U || !alarmSvc_ || !alarmSvc_->listIds) return 0U;
    return alarmSvc_->listIds(alarmSvc_->ctx, out, max);
}

bool HMIModule::readAlarmState_(AlarmId id, bool& active, bool& resettable, AlarmCondState& condition) const
{
    active = false;
    resettable = false;
    condition = AlarmCondState::Unknown;
    if (!alarmSvc_) return false;

    if (alarmSvc_->isActive) {
        active = alarmSvc_->isActive(alarmSvc_->ctx, id);
    }
    if (alarmSvc_->isResettable) {
        resettable = alarmSvc_->isResettable(alarmSvc_->ctx, id);
    }

    if (!alarmSvc_->buildAlarmState) return true;

    char json[128]{};
    if (!alarmSvc_->buildAlarmState(alarmSvc_->ctx, id, json, sizeof(json))) return true;

    uint16_t c = 2U;
    if (!findJsonUInt16_(json, "c", c)) return true;
    if (c == 0U) condition = AlarmCondState::False;
    else if (c == 1U) condition = AlarmCondState::True;
    else condition = AlarmCondState::Unknown;
    return true;
}

const char* HMIModule::alarmLabelForId_(AlarmId id) const
{
    const char* shortLabel = alarmLabelShortForId_(id);
    if (shortLabel && shortLabel[0] != '\0') return shortLabel;
    const uint32_t mask = alarmMaskFromId_(id);
    if (mask == 0U) return "";
    return runtimeUiAlarmActiveFlagLabel(mask, localeLang_);
}

const char* HMIModule::alarmLabelShortForId_(AlarmId id) const
{
    const bool en = runtimeUiIsEnglishLang(localeLang_);
    switch (id) {
        case AlarmId::PoolPsiLow: return en ? "Low PSI" : "PSI bas";
        case AlarmId::PoolPsiHigh: return en ? "High PSI" : "PSI haut";
        case AlarmId::PoolPhTankLow: return en ? "pH empty" : "pH vide";
        case AlarmId::PoolChlorineTankLow: return en ? "Chlorine empty" : "Chlore vide";
        case AlarmId::PoolPhPumpMaxUptime: return en ? "pH uptime" : "pH uptime";
        case AlarmId::PoolChlorinePumpMaxUptime: return en ? "ORP uptime" : "ORP uptime";
        case AlarmId::PoolWaterLevelLow: return en ? "Low water" : "Eau basse";
        default: return "";
    }
}

bool HMIModule::buildAlarmPageView_(ConfigMenuView& out, bool)
{
    out = ConfigMenuView{};
    snprintf(out.breadcrumb, sizeof(out.breadcrumb), "%s", runtimeUiIsEnglishLang(localeLang_) ? "Alarms" : "Alarmes");
    out.contextRef = 0U;
    out.mode = ConfigMenuMode::Browse;
    out.canHome = true;
    out.canBack = false;
    out.canValidate = false;
    out.isHome = false;

    AlarmId ids[Limits::Alarm::MaxAlarms]{};
    const uint8_t totalCount = collectAlarmIds_(ids, (uint8_t)Limits::Alarm::MaxAlarms);
    const uint8_t pageCount = totalCount == 0U
        ? 1U
        : (uint8_t)((totalCount + ConfigMenuModel::RowsPerPage - 1U) / ConfigMenuModel::RowsPerPage);
    uint8_t pageIndex = alarmPageIndex_;
    if (pageIndex >= pageCount) pageIndex = (uint8_t)(pageCount - 1U);

    out.pageIndex = pageIndex;
    out.pageCount = pageCount;

    const uint8_t start = (uint8_t)(pageIndex * ConfigMenuModel::RowsPerPage);
    uint8_t visibleCount = 0U;
    for (uint8_t row = 0; row < ConfigMenuModel::RowsPerPage; ++row) {
        const uint8_t idx = (uint8_t)(start + row);
        ConfigMenuRowView& viewRow = out.rows[row];

        if (idx >= totalCount) {
            viewRow.visible = false;
            alarmRowIds_[row] = AlarmId::None;
            alarmRowResettable_[row] = false;
            continue;
        }
        ++visibleCount;

        const AlarmId id = ids[idx];
        bool active = false;
        bool resettable = false;
        AlarmCondState condition = AlarmCondState::Unknown;
        (void)readAlarmState_(id, active, resettable, condition);

        const char* label = alarmLabelForId_(id);
        char fallback[20]{};
        if (!label || label[0] == '\0') {
            snprintf(fallback, sizeof(fallback), "Alarm %u", (unsigned)((uint16_t)id));
            label = fallback;
        }

        const bool critical = active && condition == AlarmCondState::True;
        const bool latchOk = active && !critical && resettable;
        const bool showStateValue = critical || latchOk;
        const char* stateValue = "";
        if (critical) {
            stateValue = "f";
        } else if (latchOk) {
            stateValue = "o";
        }

        viewRow.visible = true;
        viewRow.valueVisible = showStateValue;
        viewRow.editable = false;
        viewRow.dirty = false;
        viewRow.canEnter = resettable;
        viewRow.canEdit = false;
        viewRow.widget = ConfigMenuWidget::Text;
        viewRow.editType = 0U;
        snprintf(viewRow.key, sizeof(viewRow.key), "alarm_%u", (unsigned)row);
        snprintf(viewRow.label, sizeof(viewRow.label), "%s", label);
        snprintf(viewRow.value, sizeof(viewRow.value), "%s", stateValue);

        alarmRowIds_[row] = id;
        alarmRowResettable_[row] = resettable;
    }
    out.rowCountOnPage = visibleCount;

    alarmPageIndex_ = pageIndex;
    alarmPageCount_ = pageCount;
    alarmRowCount_ = visibleCount;
    return true;
}

bool HMIModule::resetAlarmRow_(uint8_t rowIndex)
{
    if (rowIndex >= ConfigMenuModel::RowsPerPage) return false;
    if (!alarmSvc_ || !alarmSvc_->reset) return false;
    if (!alarmRowResettable_[rowIndex]) return false;
    const AlarmId id = alarmRowIds_[rowIndex];
    if (id == AlarmId::None) return false;
    const bool ok = alarmSvc_->reset(alarmSvc_->ctx, id);
    if (ok) {
        viewDirty_ = true;
        queueHomePublish_(kHomePublishAlarmBits);
    }
    return ok;
}

bool HMIModule::nextAlarmPage_()
{
    if (alarmPageIndex_ + 1U >= alarmPageCount_) return false;
    ++alarmPageIndex_;
    viewDirty_ = true;
    return true;
}

bool HMIModule::prevAlarmPage_()
{
    if (alarmPageIndex_ == 0U) return false;
    --alarmPageIndex_;
    viewDirty_ = true;
    return true;
}

bool HMIModule::isAlarmPageId_(uint8_t pageId) const
{
    return isAlarmPageCode_(pageId);
}

bool HMIModule::isDisplaySleeping_() const
{
    if (driver_ == static_cast<const IHmiDriver*>(&nextion_)) {
        return nextion_.isSleeping();
    }
    if (driver_ == static_cast<const IHmiDriver*>(&remoteUdp_) &&
        remoteUdpServer_) {
        return remoteUdpServer_->isDisplaySleeping();
    }
    return false;
}

bool HMIModule::getRemoteDisplayStatus_(bool* enabled, bool* connected, uint8_t* protocolVersion) const
{
    const bool selectedRemote = bootTransportSelected_ &&
        bootTransport_ == HmiBootTransport::RemoteUdp && remoteUdpServer_;
    if (enabled) *enabled = selectedRemote;
    if (connected) *connected = selectedRemote &&
        driver_ == static_cast<const IHmiDriver*>(&remoteUdp_) && remoteUdpServer_->isDisplayOnline();
    if (protocolVersion) *protocolVersion = selectedRemote ? HMI_UDP_VERSION : 0U;
    return true;
}

bool HMIModule::getActiveDisplayIdentity_(HmiDisplayIdentity* out) const
{
    if (!out) return false;
    *out = HmiDisplayIdentity{};
    // The active transport is the boot-selected driver, not a persisted flag.
    // Never inspect or advertise an inactive UART or UDP screen for OTA.
    if (driver_ == static_cast<const IHmiDriver*>(&remoteUdp_)) {
        return remoteUdpServer_ && remoteUdpServer_->copyRemoteDisplayIdentity(out);
    }
    return driver_ == static_cast<const IHmiDriver*>(&nextion_) &&
           getLocalDisplayIdentity_(out);
}

bool HMIModule::getRemoteDisplayIp_(char* out, size_t outLen) const
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    // Never use the Waveshare's own IP as the remote ESP32 update destination.
    if (driver_ != static_cast<const IHmiDriver*>(&remoteUdp_) || !remoteUdpServer_) return false;
    return remoteUdpServer_->copyAuthenticatedRemoteIp(out, outLen);
}

bool HMIModule::getRemoteDisplayFirmwareVersion_(char* out, size_t outLen) const
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    if (driver_ != static_cast<const IHmiDriver*>(&remoteUdp_) || !remoteUdpServer_) return false;
    return remoteUdpServer_->copyRemoteFirmwareVersion(out, outLen);
}

uint32_t HMIModule::getRemoteDisplayBootGeneration_() const
{
    if (driver_ != static_cast<const IHmiDriver*>(&remoteUdp_) || !remoteUdpServer_) return 0U;
    return remoteUdpServer_->remoteBootGeneration();
}

bool HMIModule::getDisplayTransport_(char* out, size_t outLen) const
{
    if (!out || outLen == 0U) return false;
    const int n = snprintf(out, outLen, "%s", hmiBootTransportName(bootTransport_));
    return n >= 0 && static_cast<size_t>(n) < outLen;
}

bool HMIModule::getDisplayConnected_() const
{
    if (!bootTransportSelected_ || !driver_ || displayDisabledByVersion_) return false;
    if (driver_ == static_cast<const IHmiDriver*>(&nextion_)) {
        // UART was physically identified at boot and its HMI was validated.
        // No extra UART polling in MQTT and no hot failover to RemoteDisplay.
        return driverReady_ && nextion_.hasDisplayVersion();
    }
    if (driver_ == static_cast<const IHmiDriver*>(&remoteUdp_)) {
        // An online ESP32 is not sufficient: the TFT must also have
        // advertised its application version over the paired UDP session.
        return remoteUdpServer_ && remoteUdpServer_->isDisplayOnline() &&
               remoteUdpServer_->hasDisplayVersion();
    }
    return false;
}

void HMIModule::updateNextionMotionWake_(uint32_t nowMs)
{
    if (!driverReady_ || driver_ != static_cast<IHmiDriver*>(&nextion_)) return;

    // IO_ID_INVALID is the non-Waveshare default and disables motion wake.
    if (cfgData_.nextionMotionIoId == IO_ID_INVALID) return;

    uint8_t motionActive = 0U;
    IoStatus status = IO_ERR_INVALID_ARG;
    if (cfgData_.nextionMotionIoId >= IO_ID_DI_BASE && cfgData_.nextionMotionIoId < IO_ID_AI_BASE) {
        status = (ioSvc_ && ioSvc_->readDigital)
            ? ioSvc_->readDigital(ioSvc_->ctx, cfgData_.nextionMotionIoId, &motionActive, nullptr, nullptr)
            : IO_ERR_NOT_READY;
    }

    if (status != IO_OK) {
        if (!nextionMotionReadErrorLogged_) {
            LOGW("HMI Nextion motion input unavailable io_id=%u status=%u; motion wake disabled",
                 (unsigned)cfgData_.nextionMotionIoId,
                 (unsigned)status);
            nextionMotionReadErrorLogged_ = true;
        }
        nextionMotionInputReady_ = false;
        nextionMotionActiveLast_ = false;
        return;
    }

    const bool active = motionActive != 0U;
    const bool activated = active && (!nextionMotionInputReady_ || !nextionMotionActiveLast_);
    nextionMotionInputReady_ = true;
    nextionMotionActiveLast_ = active;
    nextionMotionReadErrorLogged_ = false;

    // Wake on a new motion edge even if the sleep notification was missed. If
    // the panel sleeps while the PIR remains active, wake it again immediately.
    if (!active || (!activated && !nextion_.isSleeping())) return;
    if (lastNextionMotionWakeAttemptMs_ != 0U &&
        (uint32_t)(nowMs - lastNextionMotionWakeAttemptMs_) < kNextionMotionWakeRetryMs) {
        return;
    }

    const bool reload = NextionPagePolicy::hasNativeWakePagePolicy(
        nextion_.displayIdentity(), nextion_.hasDisplayVersion() ? nextion_.displayVersion() : nullptr);
    if (reload && nextionHomeRecovery_.motion()) return;

    lastNextionMotionWakeAttemptMs_ = nowMs;
    const bool wasSleeping = nextion_.isSleeping();
    bool woke = false;
    const char* sleepProbe = "not-used";
    if (reload) {
        const auto result = nextion_.requestMotionWake();
        // A PIR edge is not a wake if the physical panel is already awake.
        // Keep the missed-notification fallback for sleeping/unresponsive panels.
        if (result == NextionDriver::MotionWakeResult::AlreadyAwake) {
            LOGD("HMI Nextion PIR ignored: display already awake");
            return;
        }
        woke = result != NextionDriver::MotionWakeResult::Failed;
        sleepProbe = result == NextionDriver::MotionWakeResult::SentFromSleep ? "asleep" : "unverified";
    } else {
        woke = nextion_.wakeFromSleep();
    }
    if (!woke) {
        LOGW("HMI Nextion motion wake failed io_id=%u", (unsigned)cfgData_.nextionMotionIoId);
        return;
    }

    if (reload) {
        // Home recovery owns the repaint after a confirmed or unverified
        // sleep, and ends as soon as the real page load is acknowledged.
        nextionHomeRecovery_.start(NextionHomeRecovery::Reason::Motion, millis());
    }
    LOGI("HMI Nextion motion wake sent io_id=%u wasSleeping=%u homeRecovery=%u sleepProbe=%s",
         (unsigned)cfgData_.nextionMotionIoId, wasSleeping ? 1U : 0U, reload ? 1U : 0U, sleepProbe);
    resetClockPublishStamps_();
    queueHomePublish_(kHomePublishAll);
    lastHomePeriodicRefreshMs_ = nowMs;
    viewDirty_ = true;
}

bool HMIModule::render_()
{
    if (!driver_) return false;
    ConfigMenuView view{};
#if FLOW_HMI_CONFIG_MENU_ENABLED
    {
        if (!ensureConfigMenuReady_()) return false;
        const uint32_t buildStartedMs = millis();
        menu_.buildView(view);
        const uint32_t buildDurationMs = (uint32_t)(millis() - buildStartedMs);
        if (buildDurationMs >= 250U) {
            LOGW("Config menu build slow ms=%lu mode=%u",
                 (unsigned long)buildDurationMs, (unsigned)view.mode);
        }
        view.contextRef = cacheCurrentConfigContext_();
    }
#else
    {
        snprintf(view.breadcrumb, sizeof(view.breadcrumb), "Configuration indisponible");
        view.contextRef = 0U;
        view.pageIndex = 0;
        view.pageCount = 1;
        view.canHome = false;
        view.canBack = false;
        view.canValidate = false;
        view.isHome = true;
        view.rowCountOnPage = 1;
        view.rows[0].visible = true;
        view.rows[0].editable = false;
        snprintf(view.rows[0].key, sizeof(view.rows[0].key), "menu");
        snprintf(view.rows[0].label, sizeof(view.rows[0].label), "Config");
        snprintf(view.rows[0].value, sizeof(view.rows[0].value), "disabled");
    }
#endif
    const uint32_t sendStartedMs = millis();
    const bool ok = driver_->renderConfigMenu(view);
    const uint32_t sendDurationMs = (uint32_t)(millis() - sendStartedMs);
    if (sendDurationMs >= 500U) {
        LOGW("Config menu transport slow ms=%lu", (unsigned long)sendDurationMs);
    }
    if (ok) {
        lastRenderMs_ = millis();
        lastConfigValueRefreshMs_ = lastRenderMs_;
    }
    return ok;
}

bool HMIModule::renderAlarmPage_()
{
    if (!driver_) return false;
    ConfigMenuView view{};
    if (!buildAlarmPageView_(view, false)) return false;
    const bool ok = driver_->renderConfigMenu(view);
    if (ok) {
        lastRenderMs_ = millis();
        lastConfigValueRefreshMs_ = lastRenderMs_;
    }
    return ok;
}

bool HMIModule::refreshConfigMenuValues_()
{
    if (!driver_) return false;

#if FLOW_HMI_CONFIG_MENU_ENABLED
    {
        if (!ensureConfigMenuReady_()) return false;
        ConfigMenuView view{};
        const uint32_t buildStartedMs = millis();
        menu_.buildView(view);
        const uint32_t buildDurationMs = (uint32_t)(millis() - buildStartedMs);
        if (buildDurationMs >= 250U) {
            LOGW("Config menu build slow ms=%lu mode=%u",
                 (unsigned long)buildDurationMs, (unsigned)view.mode);
        }
        view.contextRef = cacheCurrentConfigContext_();
        const bool ok = driver_->refreshConfigMenuValues(view);
        if (ok) lastConfigValueRefreshMs_ = millis();
        return ok;
    }
#else
    return false;
#endif
}

bool HMIModule::refreshAlarmPageValues_()
{
    if (!driver_) return false;
    ConfigMenuView view{};
    if (!buildAlarmPageView_(view, true)) return false;
    const bool ok = driver_->refreshConfigMenuValues(view);
    if (ok) lastConfigValueRefreshMs_ = millis();
    return ok;
}

bool HMIModule::buildMenuJson_(char* out, size_t outLen)
{
    if (!out || outLen == 0) return false;

#if !FLOW_HMI_CONFIG_MENU_ENABLED
    {
        DynamicJsonDocument doc(256);
        JsonObject root = doc.to<JsonObject>();
        root["ok"] = true;
        root["disabled"] = true;
        root["driver"] = driver_ ? driver_->driverId() : "";
        root["path"] = "Configuration indisponible";
        root["page"] = 1U;
        root["pages"] = 1U;
        root["rows"] = 0U;
        root["can_home"] = false;
        root["can_back"] = false;
        root["can_validate"] = false;
        const size_t written = serializeJson(root, out, outLen);
        return written > 0 && written < outLen;
    }
#else
    if (!ensureConfigMenuReady_()) return false;
    ConfigMenuView view{};
    menu_.buildView(view);
    view.contextRef = cacheCurrentConfigContext_();

    DynamicJsonDocument doc(2048);
    JsonObject root = doc.to<JsonObject>();
    root["ok"] = true;
    root["driver"] = driver_ ? driver_->driverId() : "";
    root["path"] = view.breadcrumb;
    root["ctx_ref"] = view.contextRef;
    root["page"] = (uint32_t)view.pageIndex + 1U;
    root["pages"] = (uint32_t)view.pageCount;
    root["rows"] = (uint32_t)view.rowCountOnPage;
    root["mode"] = (view.mode == ConfigMenuMode::Edit) ? "edit" : "browse";
    root["can_home"] = view.canHome;
    root["can_back"] = view.canBack;
    root["can_validate"] = view.canValidate;

    JsonArray arr = root.createNestedArray("items");
    for (uint8_t i = 0; i < ConfigMenuModel::RowsPerPage; ++i) {
        const ConfigMenuRowView& row = view.rows[i];
        if (!row.visible) continue;
        JsonObject it = arr.createNestedObject();
        it["i"] = i;
        it["key"] = row.key;
        it["label"] = row.label;
        it["value"] = row.value;
        it["value_visible"] = row.valueVisible;
        it["can_enter"] = row.canEnter;
        it["can_edit"] = row.canEdit;
        it["editable"] = row.editable;
        it["dirty"] = row.dirty;
        it["widget"] = (uint8_t)row.widget;
    }

    const size_t written = serializeJson(root, out, outLen);
    return written > 0 && written < outLen;
#endif
}

void HMIModule::loop()
{
    pendingDataKeys_.drain(8, [this](DataKey key) {
        const DataChangedPayload payload{key};
        Event event{};
        event.id = EventId::DataChanged;
        event.payload = &payload;
        event.len = sizeof(payload);
        handleEvent_(event);
    });

    const uint32_t wsLedNow = millis();
    // Expire only the command notification, never the underlying safety lock.
    if (interlockNoticeActive_ && uint32_t(wsLedNow - interlockNoticeAtMs_) >= 5000U)
        setHomeErrorMessage_("", false);
    applyWs2812AutoWifiProfile_();
    ws2812StatusLed_.tick(wsLedNow);
    logHmiLedDebug_(wsLedNow);

    synchronizeLocalDisplayUpdateMode_();
    bool localDisplayUpdateActive = false;
    portENTER_CRITICAL(&localDisplayUpdateMux_);
    localDisplayUpdateActive = localDisplayUpdateActive_;
    portEXIT_CRITICAL(&localDisplayUpdateMux_);
    if (localDisplayUpdateActive) {
        venice_.tick(millis(), ioSvc_, waterTempIoId_);
        delayNextCycle(pdMS_TO_TICKS(20));
        return;
    }

    selectBootTransport_();
    if (driver_) {
        if (!driverReady_) {
            driverReady_ = driver_->begin();
            if (!driverReady_) {
                venice_.tick(millis(), ioSvc_, waterTempIoId_);
                delayNextCycle(pdMS_TO_TICKS(500));
                return;
            }
            if (!validateDriverDisplayVersion_(driver_ == static_cast<IHmiDriver*>(&nextion_))) {
                delayNextCycle(pdMS_TO_TICKS(25));
                return;
            }
            resetClockPublishStamps_();
            viewDirty_ = true;
            queueHomePublish_(kHomePublishAll);
            lastHomePeriodicRefreshMs_ = millis();
            lastNextionPageProbeMs_ = 0U;
            if (driver_ == static_cast<IHmiDriver*>(&nextion_)) {
                const bool woke = nextion_.wakeFromSleep();
                LOGI("HMI boot wakeFromSleep sent=%d", woke ? 1 : 0);
            }
            nextionSleepPending_ = true;
            lastNextionSleepAttemptMs_ = 0U;
            LOGI("HMI driver ready id=%s", driver_ ? driver_->driverId() : "none");
            rtcPushPending_ = true;
            lastRtcPushAttemptMs_ = 0;
        }

        if (driverReady_ &&
            driver_ == static_cast<IHmiDriver*>(&remoteUdp_) &&
            remoteUdpServer_ &&
            remoteUdpServer_->consumeDisplayVersionChanged() &&
            !validateDriverDisplayVersion_(false)) {
            delayNextCycle(pdMS_TO_TICKS(25));
            return;
        }

        if (driverReady_ && driver_ == static_cast<IHmiDriver*>(&remoteUdp_) &&
            remoteUdpServer_ && remoteUdpServer_->consumeFullRefreshRequested()) {
            nextionSleepPending_ = true;
            lastNextionSleepAttemptMs_ = 0U;
            // Pairing can complete after the Nextion has already reported its
            // initial Home page. If that one-shot event is missed, Home remains
            // invisible forever and flushHomePublish_() silently drops all
            // measurements. FullRefresh is an explicit request to resync the
            // remote display; recover Home when no other page is active.
            if (!homePageVisible_ && !functionsPageVisible_() && !configMenuActive_ && !alarmPageActive_) {
                homePageVisible_ = true;
                LOGI("HMI remote Home restored by FullRefresh");
            }
            resetClockPublishStamps_();
            queueHomePublish_(kHomePublishAll);
            lastHomePeriodicRefreshMs_ = millis();
            rtcPushPending_ = true;
            lastRtcPushAttemptMs_ = 0;
            viewDirty_ = true;
        }

        // Keep the 3.5/5/7-inch Nextion on its temporary black OTA screen
        // while the ESP32-S3 is being updated. Do not mix normal UART
        // rendering, page probes or serial event polling into this overlay.
        // FirmwareUpdateModule requests this ONLY for Waveshare/SPIFFS OTA;
        // never for a .tft upgrade, which owns the UART separately.
        bool firmwareScreenRequested = false;
        portENTER_CRITICAL(&localDisplayUpdateMux_);
        firmwareScreenRequested = firmwareUpdateScreenRequested_;
        portEXIT_CRITICAL(&localDisplayUpdateMux_);
        if (driverReady_ && driver_ == static_cast<IHmiDriver*>(&nextion_)) {
            if (firmwareScreenRequested) {
                const uint32_t overlayNow = millis();
                if (!firmwareUpdateScreenDrawn_ &&
                    (firmwareUpdateScreenDrawAttemptMs_ == 0U ||
                     (uint32_t)(overlayNow - firmwareUpdateScreenDrawAttemptMs_) >= 2000U)) {
                    firmwareUpdateScreenDrawAttemptMs_ = overlayNow;
                    firmwareUpdateScreenDrawn_ = nextion_.showFirmwareUpdateScreen(false);
                    firmwareUpdateScreenWakeMs_ = millis();
                    LOGI("HMI local ESP32 OTA overlay started ok=%u",
                         firmwareUpdateScreenDrawn_ ? 1U : 0U);
                }
                if (firmwareUpdateScreenDrawn_ &&
                    (uint32_t)(overlayNow - firmwareUpdateScreenWakeMs_) >= 15000U) {
                    firmwareUpdateScreenWakeMs_ = overlayNow;
                    (void)nextion_.wakeFromSleep();
                }
                venice_.tick(millis(), ioSvc_, waterTempIoId_);
                delayNextCycle(pdMS_TO_TICKS(40));
                return;
            }
            if (firmwareUpdateScreenDrawn_) {
                const bool restored = nextion_.restoreFirmwareUpdateScreen();
                firmwareUpdateScreenDrawn_ = false;
                firmwareUpdateScreenDrawAttemptMs_ = 0U;
                firmwareUpdateScreenWakeMs_ = 0U;
                viewDirty_ = true;
                resetClockPublishStamps_();
                queueHomePublish_(kHomePublishAll);
                lastNextionPageProbeMs_ = 0U;
                LOGI("HMI local ESP32 OTA overlay restored ok=%u",
                     restored ? 1U : 0U);
            }
        }
        HmiEvent ev{};
        while (driver_->pollEvent(ev)) {
            handleDriverEvent_(ev);
        }
        // Only HomeSyncRequest confirms that the page load script ran.
        // Motion recovery is allowed to return to Home even from a menu;
        // boot recovery retains its existing navigation and sleep guards.
        if (nextionHomeRecovery_.pending() &&
            driverReady_ && driver_ == static_cast<IHmiDriver*>(&nextion_) &&
            (nextionHomeRecovery_.motion() ||
             (!nextion_.isSleeping() && !configMenuActive_ && !alarmPageActive_))) {
            const bool motion = nextionHomeRecovery_.motion();
            const auto action = nextionHomeRecovery_.advance(millis());
            if (action == NextionHomeRecovery::Action::Reload) {
                const bool sent = nextion_.requestHomePage();
                LOGI("HMI Nextion %s Home recovery attempt=%u/%u sent=%u",
                     motion ? "PIR" : "boot", (unsigned)nextionHomeRecovery_.attempts(),
                     (unsigned)NextionHomeRecovery::MaxAttempts, sent ? 1U : 0U);
            } else if (action == NextionHomeRecovery::Action::Expired) {
                LOGW("HMI Nextion %s Home unconfirmed after %u retries (check UART RX/pageHome)",
                     motion ? "PIR" : "boot", (unsigned)NextionHomeRecovery::MaxAttempts);
            }
        }
    } else {
        driverReady_ = false;
    }

    const uint32_t now = millis();
    // Apply independently of Home rendering, including when the display is asleep.
    // A periodic remote resend also covers packet loss, reconnection and panel resets.
    const bool localNextion = driver_ == static_cast<IHmiDriver*>(&nextion_);
    const bool remoteNextion = driver_ == static_cast<IHmiDriver*>(&remoteUdp_);
    // Synchronous UART reads clear queued input before asking a question.
    // Do not consume an in-flight HomeSync while restoring Home after PIR.
    if (driverReady_ && (localNextion || remoteNextion) &&
        !nextionHomeRecovery_.motion() &&
        (nextionSleepPending_ || remoteNextion) &&
        (lastNextionSleepAttemptMs_ == 0U ||
         (uint32_t)(now - lastNextionSleepAttemptMs_) >= (nextionSleepPending_ ? 1000U : 10000U))) {
        lastNextionSleepAttemptMs_ = now;
        const uint16_t seconds = cfgData_.nextionSleepTimeout;
        const bool applied = localNextion
            ? nextion_.configureSleep(seconds, true, false)
            : remoteUdpServer_ && remoteUdpServer_->sendSleepTimeout(seconds);
        if (applied) nextionSleepPending_ = false;
    }
    updateNextionMotionWake_(now);
    if (homeBindingsRefreshPending_) {
        homeBindingsRefreshPending_ = false;
        refreshHomeBindings_();
    }
    const bool displaySleeping = isDisplaySleeping_();
    if (driverReady_ &&
        driver_ == static_cast<IHmiDriver*>(&nextion_) &&
        !displaySleeping) {
        uint8_t nextionPage = 0xFFU;
        if (nextion_.currentPage(nextionPage)) {
            lastNextionPageProbeMs_ = 0U;
        } else {
            const uint32_t probeFastWindowMs =
                (uint32_t)kNextionPageProbeInitialAttempts * kNextionPageProbeInitialPeriodMs;
            const uint32_t probePeriodMs =
                ((uint32_t)(now - lastHomePeriodicRefreshMs_) < probeFastWindowMs)
                    ? kNextionPageProbeInitialPeriodMs
                    : kNextionPageProbeSteadyPeriodMs;
            if (lastNextionPageProbeMs_ == 0U ||
                (uint32_t)(now - lastNextionPageProbeMs_) >= probePeriodMs) {
                uint32_t pending = 0U;
                portENTER_CRITICAL(&homePublishMux_);
                pending = homePublishMask_;
                portEXIT_CRITICAL(&homePublishMux_);
                lastNextionPageProbeMs_ = now;
                const bool sent = nextion_.requestPageReport();
                LOGD("HMI Nextion page probe sent=%d period_ms=%lu since_boot_ms=%lu home=%d cfg=%d alarm=%d pending=0x%03lx",
                     sent ? 1 : 0,
                     (unsigned long)probePeriodMs,
                     (unsigned long)(now - lastHomePeriodicRefreshMs_),
                     homePageVisible_ ? 1 : 0,
                     configMenuActive_ ? 1 : 0,
                     alarmPageActive_ ? 1 : 0,
                     (unsigned long)pending);
            }
        }
    }
    if (driverReady_ &&
        driver_ == static_cast<IHmiDriver*>(&nextion_) &&
        !displaySleeping &&
        !nextionHomeRecovery_.motion() &&
        !configMenuActive_ &&
        (uint32_t)(now - lastDisplayVersionProbeMs_) >= kDisplayVersionProbePeriodMs) {
        lastDisplayVersionProbeMs_ = now;
        const bool hadVersion = nextion_.hasDisplayVersion();
        char previousVersion[HMI_DISPLAY_VERSION_TEXT_MAX]{};
        if (hadVersion) {
            strncpy(previousVersion, nextion_.displayVersion(), sizeof(previousVersion) - 1U);
            previousVersion[sizeof(previousVersion) - 1U] = '\0';
        }
        if (nextion_.detectDisplayVersion(0U, true)) {
            const char* currentVersion = nextion_.displayVersion();
            if (!hadVersion || strcmp(currentVersion, previousVersion) != 0) {
                LOGI("Ecran Nextion version relue: %s -> %s",
                     hadVersion ? previousVersion : "",
                     currentVersion);
            }
            (void)validateDriverDisplayVersion_(false);
        }
        if (!nextion_.hasDisplayIdentity()) {
            (void)nextion_.detectDisplayIdentity(0U, true);
        }
    }
    if (kFrontLedsSupported && cfgData_.ledsEnabled) {
        if (frontLedPanel_.isReady() &&
            (uint32_t)(now - lastLedPageToggleMs_) >= kLedPageTogglePeriodMs) {
            lastLedPageToggleMs_ = now;
            const uint8_t nextPage = (ledPage_ == 1U) ? 2U : 1U;
            ledPage_ = nextPage;
            applyLedMask_(true);
        }
        if (!ledMaskValid_ || (uint32_t)(now - lastLedApplyTryMs_) >= 1000U) {
            applyLedMask_();
            lastLedApplyTryMs_ = now;
        }
    } else if (kFrontLedsSupported &&
               frontLedPanel_.isReady() &&
               frontLedPanel_.isEnabled() &&
               (uint32_t)(now - lastLedApplyTryMs_) >= 1000U) {
        (void)frontLedPanel_.setEnabled(false);
        lastLedApplyTryMs_ = now;
    }
    if (!nextionHomeRecovery_.motion()) serviceRtcBridge_(now);
    queueClockPublishIfDue_(now);
    refreshLocale_();
    if (driverReady_ &&
        driver_ &&
        (homePageVisible_ || functionsPageVisible_()) &&
        !displaySleeping &&
        !configMenuActive_ &&
        !alarmPageActive_ &&
        (uint32_t)(now - lastHomePeriodicRefreshMs_) >= kHomePeriodicRefreshPeriodMs) {
        lastHomePeriodicRefreshMs_ = now;
        queueHomePublish_(homePageVisible_ ? kHomePublishAll : kHomePublishStateBits);
        LOGD("HMI periodic Home refresh queued");
    }
    if (alarmPageActive_ && driver_ && !displaySleeping && viewDirty_) {
        if (renderAlarmPage_()) {
            viewDirty_ = false;
        }
    } else if (alarmPageActive_ &&
               driver_ &&
               !displaySleeping &&
               (uint32_t)(now - lastConfigValueRefreshMs_) >= 2000U) {
        (void)refreshAlarmPageValues_();
    } else if (kConfigMenuEnabled && configMenuActive_ && driver_ && !displaySleeping && viewDirty_) {
        if (render_()) {
            viewDirty_ = false;
        }
    } else if (kConfigMenuEnabled &&
               configMenuActive_ &&
               menu_.isEditing() &&
               driver_ &&
               !displaySleeping &&
               (uint32_t)(now - lastConfigValueRefreshMs_) >= 5000U) {
        // Browse pages are static until a ConfigChanged/page event marks them
        // dirty. Polling all six navigation rows every 5 s saturates serial
        // traffic and delays touch handling, especially on remote UDP links.
        (void)refreshConfigMenuValues_();
    }
    // Keep queued telemetry until the native or fallback Home load confirms
    // completion. Do not paint or send state into Home while it is waking.
    if (!nextionHomeRecovery_.motion()) {
        if (nextionSkinPending_ && driverReady_ && !displaySleeping && publishHomeStateBits_()) {
            nextionSkinPending_ = false;
        }
        if (!displaySleeping && (homePageVisible_ || functionsPageVisible_())) {
            flushHomePublish_();
        }
    }

    if (driver_) driver_->tick(now);
    venice_.tick(now, ioSvc_, waterTempIoId_);
    delayNextCycle(pdMS_TO_TICKS(25));
}
