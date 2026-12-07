/**
 * @file NextionDriver.cpp
 * @brief Implementation file.
 */

#include "Modules/HMIModule/Drivers/NextionDriver.h"
#include "../../../../../shared/hmi/NextionFirmwareUpdateOverlay.h"
#include "../../../../../shared/hmi/NextionHomeSkin.h"
#include "../../../../../shared/hmi/NextionPagePolicy.h"
#include "Modules/HMIModule/Drivers/NextionDisplayIdentity.h"

#include <stdarg.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

static constexpr uint8_t NEXTION_FF = 0xFF;
static constexpr uint8_t NEXTION_RSP_STRING = 0x70;
static constexpr uint8_t NEXTION_RSP_NUMBER = 0x71;
static constexpr uint8_t NEXTION_RSP_PAGE = 0x66;
static constexpr uint8_t NEXTION_RSP_TOUCH = 0x65;
static constexpr uint8_t NEXTION_RSP_SLEEP = 0x86;
static constexpr uint8_t NEXTION_RSP_WAKE = 0x87;
static constexpr uint8_t NEXTION_CUSTOM_START = '#';
static constexpr uint8_t NEXTION_CMD_PAGE = 0x50;
static constexpr uint8_t NEXTION_CMD_NAV = 0x51;
static constexpr uint8_t NEXTION_CMD_ROW_ACTIVATE = 0x52;
static constexpr uint8_t NEXTION_CMD_ROW_TOGGLE = 0x53;
static constexpr uint8_t NEXTION_CMD_ROW_CYCLE = 0x54;
static constexpr uint8_t NEXTION_CMD_ROW_EDIT = 0x55;
static constexpr uint8_t NEXTION_CMD_ROW_SET_TEXT = 0x56;
static constexpr uint8_t NEXTION_CMD_ROW_SET_SLIDER = 0x57;
static constexpr uint8_t NEXTION_CMD_HOME_ACTION = 0x60;

static constexpr uint8_t NAV_HOME = 1;
static constexpr uint8_t NAV_BACK = 2;
static constexpr uint8_t NAV_VALIDATE = 3;
static constexpr uint8_t NAV_NEXT = 4;
static constexpr uint8_t NAV_PREV = 5;
static constexpr uint8_t NAV_CONFIG_EXIT = 6;
static constexpr uint8_t HOME_ACTION_FILTRATION = 1;
static constexpr uint8_t HOME_ACTION_AUTO_MODE = 2;
static constexpr uint8_t HOME_ACTION_SYNC = 3;
static constexpr uint8_t HOME_ACTION_CONFIG_OPEN = 4;
static constexpr uint8_t HOME_ACTION_PH_PUMP = 5;
static constexpr uint8_t HOME_ACTION_ORP_PUMP = 6;
static constexpr uint8_t HOME_ACTION_PH_PUMP_TOGGLE = 7;
static constexpr uint8_t HOME_ACTION_ORP_PUMP_TOGGLE = 8;
static constexpr uint8_t HOME_ACTION_FILTRATION_TOGGLE = 9;
static constexpr uint8_t HOME_ACTION_AUTO_MODE_TOGGLE = 10;
static constexpr uint8_t HOME_ACTION_ORP_AUTO_MODE_TOGGLE = 11;
static constexpr uint8_t HOME_ACTION_PH_AUTO_MODE_TOGGLE = 12;
static constexpr uint8_t HOME_ACTION_WINTER_MODE_TOGGLE = 13;
static constexpr uint8_t HOME_ACTION_LIGHTS_TOGGLE = 14;
static constexpr uint8_t HOME_ACTION_ROBOT_TOGGLE = 15;
static constexpr uint8_t HOME_ACTION_DISPLAY_WIFI_FACTORY_RESET = 16;
static constexpr uint8_t HOME_ACTION_HEATER_TOGGLE = 17;
static constexpr uint8_t HOME_ACTION_ANIM_CAPABILITIES = 18;
static constexpr uint8_t HOME_ACTION_FILLING_TOGGLE = 19;

namespace NextionObject {
static constexpr const char* WaterTempText = "globals.vaWaterTemp";
static constexpr const char* AirTempText = "globals.vaAirTemp";
static constexpr const char* PhText = "globals.vaPhValue";
static constexpr const char* OrpText = "globals.vaOrpValue";
static constexpr const char* TimeText = "tTime";
static constexpr const char* DateText = "tDate";
static constexpr const char* ErrorMessageText = "globals.vaErrMsg";
static constexpr const char* DayText = "globals.vaDayText";
static constexpr const char* MonthText = "globals.vaMonthText";
static constexpr const char* AnimPressure = "globals.vaAnPrBar";
static constexpr const char* AnimTotal = "globals.vaAnM3";
static constexpr const char* AnimIndex = "globals.vaAnIdx";
static constexpr const char* AnimPhLevel = "globals.vaAnPHpc";
static constexpr const char* AnimTreatmentLevel = "globals.vaAnORpc";
static constexpr const char* AnimWeather = "globals.vaAnWX";
static constexpr const char* AnimFlow = "globals.vaAnFlow";
static constexpr const char* AnimRpm = "globals.vaAnRPM";
static constexpr const char* AnimPacSetpoint = "globals.vaAnPACsp";
static constexpr const char* PhGaugePercent = "vapHPercent";
static constexpr const char* OrpGaugePercent = "vaOrpPercent";
static constexpr const char* StateBits = "globals.vaStates";
static constexpr const char* AlarmBits = "globals.vaAlarms";
static constexpr const char* DisplayVersionExpr = "globals.vaVersion.txt";
} // namespace NextionObject

static bool versionMajorEquals_(const char* version, uint8_t expected)
{
    if (!version || version[0] < '0' || version[0] > '9') return false;
    uint16_t major = 0U;
    size_t pos = 0U;
    while (version[pos] >= '0' && version[pos] <= '9') {
        major = (uint16_t)(major * 10U + (uint16_t)(version[pos] - '0'));
        if (major > 99U) return false;
        ++pos;
    }
    return pos > 0U && version[pos] == '.' && major == expected;
}

static bool isVersionTextValid_(const char* version)
{
    if (!version) return false;
    uint8_t part = 0U;
    uint8_t digits = 0U;
    for (size_t i = 0U; version[i] != '\0'; ++i) {
        const char c = version[i];
        if (c >= '0' && c <= '9') {
            if (++digits > 2U) return false;
            continue;
        }
        if (c == '.' && digits > 0U && part < 2U) {
            ++part;
            digits = 0U;
            continue;
        }
        return false;
    }
    return part == 2U && digits > 0U;
}

static bool isAlarmRowKey_(const char* key)
{
    return key &&
           key[0] == 'a' &&
           key[1] == 'l' &&
           key[2] == 'a' &&
           key[3] == 'r' &&
           key[4] == 'm' &&
           key[5] == '_';
}

} // namespace

bool NextionDriver::begin()
{
    if (started_) return true;
    if (!cfg_.serial) return false;

    if (cfg_.rxPin >= 0 && cfg_.txPin >= 0) {
        cfg_.serial->begin(cfg_.baud, SERIAL_8N1, cfg_.rxPin, cfg_.txPin);
    } else {
        cfg_.serial->begin(cfg_.baud);
    }
    delay(30);
    started_ = true;
    pageReady_ = false;
    versionDetected_ = false;
    presentation_.reset();
    communicationDetected_ = false;
    identityDetected_ = false;
    displayIdentity_ = HmiDisplayIdentity{};
    homeStateKnown_ = false;
    displayVersion_[0] = '\0';
    lastRenderMs_ = 0;
    sleeping_ = false;
    firmwareUpdateScreenActive_ = false;
    homeNavigation_.reset();
    firmwareUpdateRestorePage_ = cfg_.homePageId;
    customFrameActive_ = false;
    customExpectedLen_ = 0;
    customLen_ = 0;
    pageResponseActive_ = false;
    pageResponseLen_ = 0;
    touchResponseActive_ = false;
    touchResponseLen_ = 0;
    currentPageKnown_ = false;
    currentPage_ = 0;
    configVisibilityMask_ = 0U;
    configVisibilityKnownMask_ = 0U;

    (void)refreshSleepState();
    (void)detectDisplayIdentity();
    (void)detectDisplayVersion();
    // Flow.io alone selects the skin using the existing UDP HomeStateBits.
    // Probe the marker before attempting pageHomeAnim: old TFTs stay Origin.
    // ESP32 OTA leaves the independent Nextion running, including any
    // pixel-only black update overlay. A page reload after ESP32 reboot
    // is required to recover all of the existing HMI components.
    // No .tft data is written and no HMI assets are changed.
    // The HMI 7.0.0 page 0 is "globals", not the visible Home page.
    // Always use its symbolic name: the numeric ID differs across HMIs.
    // A compatible screen can wait briefly for Flow.io's authoritative skin.
    // Legacy screens and disconnected installations retain an Origin fallback.
    bootHomePending_ = homeNavigation_.dualHomeAvailable();
    bootHomeStartedMs_ = millis();
    if (!bootHomePending_) (void)requestHomePage();
    return true;
}

bool NextionDriver::requestHomePage()
{
    if (!started_ || !cfg_.serial || firmwareUpdateScreenActive_) return false;
    if (sleeping_ && !wakeFromSleep()) return false;
    if (!homeNavigation_.requestHome(
            [this](const char* name, uint32_t value) { return sendNum_(name, value); },
            [this](const char* cmd) { return sendCmd_(cmd); })) return false;
    bootHomePending_ = false;
    currentPageKnown_ = false;
    pageReady_ = false;
    return true;
}

void NextionDriver::tick(uint32_t nowMs)
{
    if (bootHomePending_ && !sleeping_ && !firmwareUpdateScreenActive_ &&
        (uint32_t)(nowMs - bootHomeStartedMs_) >= 5000U) {
        (void)requestHomePage();
    }
}

bool NextionDriver::sendCmd_(const char* cmd)
{
    return sendRawCmd_(cmd);
}

bool NextionDriver::sendRawCmd_(const char* cmd)
{
    if (!started_ || !cfg_.serial || !cmd) return false;
    emitDebug_("tx-cmd", reinterpret_cast<const uint8_t*>(cmd), (uint8_t)strnlen(cmd, TxBufSize - 1U));
    cfg_.serial->print(cmd);
    cfg_.serial->write(NEXTION_FF);
    cfg_.serial->write(NEXTION_FF);
    cfg_.serial->write(NEXTION_FF);
    return true;
}

bool NextionDriver::requestPageReport()
{
    if (sleeping_) return false;
    return sendCmd_("sendme");
}

bool NextionDriver::currentPage(uint8_t& out) const
{
    if (!currentPageKnown_) return false;
    out = currentPage_;
    return true;
}

bool NextionDriver::isHomePage() const
{
    return currentPageKnown_ && isHomePageId_(currentPage_);
}

bool NextionDriver::isConfigPage() const
{
    return currentPageKnown_ && isMenuPageId_(currentPage_);
}

bool NextionDriver::isAlarmPage() const
{
    return currentPageKnown_ && isAlarmPageId_(currentPage_);
}

bool NextionDriver::setTouchEnabled(bool enabled)
{
    if (sleeping_) return false;
    return sendCmdFmt_("tsw 255,%u", enabled ? 1U : 0U);
}

bool NextionDriver::setObjectVisible(const char* objectName, bool visible)
{
    if (!started_ || !objectName || objectName[0] == '\0') return false;
    if (sleeping_) return false;
    return sendCmdFmt_("vis %s,%u", objectName, visible ? 1U : 0U);
}

bool NextionDriver::setNumericValue(const char* objectName, uint32_t value)
{
    if (!started_ || sleeping_) return false;
    return sendNum_(objectName, value);
}

bool NextionDriver::uploadFirmware(size_t imageSize, HmiFirmwareReadCallback read, void* readCtx)
{
    // Keep the previously validated baud rate and 4096-byte ACK protocol.
    static constexpr uint32_t UploadBaud = 460800U;
    static constexpr size_t UploadPacketSize = 4096U;
    uploadFailure_ = "tft_uart_not_ready";
    lastUploadCommandBaud_ = 0U;

    if (!started_ || !cfg_.serial || sleeping_ || !read || imageSize == 0U || imageSize > UINT32_MAX) {
        return false;
    }

    uint8_t* packet = new (std::nothrow) uint8_t[UploadPacketSize];
    if (!packet) {
        uploadFailure_ = "tft_uart_packet_alloc_failed";
        return false;
    }

    while (cfg_.serial->available() > 0) (void)cfg_.serial->read();
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;

    size_t firstChunkSize = imageSize < UploadPacketSize ? imageSize : UploadPacketSize;
    if (!read(readCtx, packet, firstChunkSize, 10000U)) {
        uploadFailure_ = "tft_uart_first_packet_read_failed";
        delete[] packet;
        return false;
    }

    // After an interrupted TFT upload a Nextion can boot with its factory
    // 9600-baud command UART even though the previous HMI used cfg_.baud.
    // Retry only the initial whmi-wri handshake: never change the established
    // 460800-baud TFT transfer, and never write any TFT byte without 0x05.
    // The first attempt deliberately preserves the previously working path.
    const uint32_t commandBauds[] = {cfg_.baud, 9600U};
    bool uploadReady = false;
    for (size_t attempt = 0U; attempt < 2U && !uploadReady; ++attempt) {
        const uint32_t commandBaud = commandBauds[attempt];
        if (attempt > 0U && commandBaud == commandBauds[0]) continue;

        cfg_.serial->updateBaudRate(commandBaud);
        while (cfg_.serial->available() > 0) (void)cfg_.serial->read();
        lastUploadCommandBaud_ = commandBaud;

        if (attempt > 0U) {
            // Nextion upload protocol v1.1: exit active reparse mode, then
            // resynchronize with an empty command. Only run this recovery
            // preamble after the normal initial ACK was absent.
            (void)sendCmd_("DRAKJHSUYDGBNCJHGJKSHBDN");
            (void)sendCmd_("");
            cfg_.serial->flush();
            delay(40U);
            while (cfg_.serial->available() > 0) (void)cfg_.serial->read();
        }

        if (!sendCmdFmt_("whmi-wri %lu,%lu,0",
                         (unsigned long)imageSize, (unsigned long)UploadBaud)) {
            uploadFailure_ = "tft_uart_whmi_command_failed";
            break;
        }
        cfg_.serial->flush();
        cfg_.serial->updateBaudRate(UploadBaud);
        uploadReady = waitUploadAck_(2000U);
        if (!uploadReady) {
            uploadFailure_ = "tft_uart_initial_ack_timeout";
            // Restore the original UART before a recovery attempt or exit.
            cfg_.serial->updateBaudRate(cfg_.baud);
        }
    }
    if (!uploadReady) {
        delete[] packet;
        return false;
    }

    size_t offset = 0U;
    bool ok = true;
    while (offset < imageSize) {
        const size_t chunkSize = (imageSize - offset < UploadPacketSize)
                                     ? imageSize - offset
                                     : UploadPacketSize;
        if (offset > 0U && !read(readCtx, packet, chunkSize, 10000U)) {
            uploadFailure_ = "tft_uart_packet_read_failed";
            ok = false;
            break;
        }
        if (cfg_.serial->write(packet, chunkSize) != chunkSize) {
            uploadFailure_ = "tft_uart_packet_write_failed";
            ok = false;
            break;
        }
        cfg_.serial->flush();
        if (!waitUploadAck_(5000U)) {
            uploadFailure_ = "tft_uart_packet_ack_timeout";
            ok = false;
            break;
        }
        offset += chunkSize;
    }

    cfg_.serial->updateBaudRate(cfg_.baud);
    delete[] packet;
    // The final 0x05 acknowledges reception, not internal TFT validation.
    // Keep the caller's UART mutex held and listen without sending commands
    // until the panel announces successful initialization (upload protocol v1.1).
    if (ok) {
        static constexpr uint32_t ReadyTimeoutMs = 45000U;
        const uint32_t readyStarted = millis();
        uint8_t matched = 0U;
        bool ready = false;
        while (!ready && (uint32_t)(millis() - readyStarted) < ReadyTimeoutMs) {
            while (cfg_.serial->available() > 0) {
                const int value = cfg_.serial->read();
                if (matched == 0U) {
                    if (value == 0x88) matched = 1U;
                } else if (value == 0xFF) {
                    if (++matched == 4U) { ready = true; break; }
                } else {
                    matched = value == 0x88 ? 1U : 0U;
                }
            }
            if (!ready) delay(1);
        }
        if (!ready) {
            uploadFailure_ = "tft_uart_ready_timeout";
            ok = false;
        }
    }
    versionDetected_ = false;
    presentation_.reset();
    homeNavigation_.reset(true);
    displayVersion_[0] = '\0';
    identityDetected_ = false;
    displayIdentity_ = HmiDisplayIdentity{};
    homeStateKnown_ = false;
    communicationDetected_ = false;
    pageReady_ = false;
    currentPageKnown_ = false;
    if (ok) uploadFailure_ = nullptr;
    return ok;
}

bool NextionDriver::waitUploadAck_(uint16_t timeoutMs)
{
    if (!cfg_.serial) return false;
    const uint32_t startedAtMs = millis();
    while ((uint32_t)(millis() - startedAtMs) < timeoutMs) {
        while (cfg_.serial->available() > 0) {
            const int value = cfg_.serial->read();
            if (value == 0x05) return true;
        }
        delay(1);
    }
    return false;
}

bool NextionDriver::sendCmdFmt_(const char* fmt, ...)
{
    if (!fmt) return false;
    char cmd[TxBufSize]{};
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(cmd, sizeof(cmd), fmt, ap);
    va_end(ap);
    if (n <= 0 || (size_t)n >= sizeof(cmd)) return false;
    return sendCmd_(cmd);
}

bool NextionDriver::syncHomeSkin_()
{
    return homeNavigation_.sync(
        [this](const char* name, uint32_t value) { return sendNum_(name, value); });
}

bool NextionDriver::sendNum_(const char* objectName, uint32_t value)
{
    if (!objectName || objectName[0] == '\0') return false;
    return sendCmdFmt_("%s.val=%lu", objectName, (unsigned long)value);
}

bool NextionDriver::sendInt_(const char* objectName, int32_t value)
{
    if (!objectName || objectName[0] == '\0') return false;
    return sendCmdFmt_("%s.val=%ld", objectName, (long)value);
}

bool NextionDriver::sendText_(const char* objectName, const char* value, bool latin)
{
    char cmd[TxBufSize]{};
    return NextionTextEncoding::command(cmd, sizeof(cmd), objectName, value, latin) && sendCmd_(cmd);
}

const char* NextionDriver::homeTextObjectName_(HmiHomeTextField field) const
{
    switch (field) {
        case HmiHomeTextField::WaterTemp:
            return NextionObject::WaterTempText;
        case HmiHomeTextField::AirTemp:
            return NextionObject::AirTempText;
        case HmiHomeTextField::Ph:
            return NextionObject::PhText;
        case HmiHomeTextField::Orp:
            return NextionObject::OrpText;
        case HmiHomeTextField::Time:
            return NextionObject::TimeText;
        case HmiHomeTextField::Date:
            return NextionObject::DateText;
        case HmiHomeTextField::ErrorMessage:
            return NextionObject::ErrorMessageText;
        case HmiHomeTextField::DayText:
            return NextionObject::DayText;
        case HmiHomeTextField::MonthText:
            return NextionObject::MonthText;
        case HmiHomeTextField::PressureBar: return NextionObject::AnimPressure;
        case HmiHomeTextField::WaterTotalM3: return NextionObject::AnimTotal;
        case HmiHomeTextField::WaterCounterIndex: return NextionObject::AnimIndex;
        case HmiHomeTextField::TankPhPercent: return NextionObject::AnimPhLevel;
        case HmiHomeTextField::TankTreatmentPercent: return NextionObject::AnimTreatmentLevel;
        case HmiHomeTextField::WeatherCode: return NextionObject::AnimWeather;
        case HmiHomeTextField::FlowM3H: return NextionObject::AnimFlow;
        case HmiHomeTextField::FiltrationRpm: return NextionObject::AnimRpm;
        case HmiHomeTextField::PacSetpointC: return NextionObject::AnimPacSetpoint;
        default:
            return nullptr;
    }
}

const char* NextionDriver::homeGaugeObjectName_(HmiHomeGaugeField field) const
{
    switch (field) {
        case HmiHomeGaugeField::PhPercent:
            return NextionObject::PhGaugePercent;
        case HmiHomeGaugeField::OrpPercent:
            return NextionObject::OrpGaugePercent;
        default:
            return nullptr;
    }
}

bool NextionDriver::publishHomeText(HmiHomeTextField field, const char* text)
{
    if (!started_) return false;
    if (sleeping_) return false;
    return sendText_(homeTextObjectName_(field), text,
        NextionTextEncoding::legacyLatinMonth(field, homeNavigation_.selectedAnim(), presentation_.utf8Fonts()));
}

bool NextionDriver::publishHomeGaugePercent(HmiHomeGaugeField field, uint16_t percent)
{
    if (!started_) return false;
    if (sleeping_) return false;
    return sendNum_(homeGaugeObjectName_(field), percent);
}

void NextionDriver::cacheHomeSkin(uint32_t stateBits)
{
    homeNavigation_.cacheStateBits(stateBits);
}

bool NextionDriver::syncCachedHomeSkin()
{
    return started_ && !sleeping_ && !firmwareUpdateScreenActive_ && syncHomeSkin_();
}

bool NextionDriver::publishHomeStateBits(uint32_t stateBits)
{
    cacheHomeSkin(stateBits);
    if (!started_ || sleeping_ || firmwareUpdateScreenActive_) return false;
    if (bootHomePending_ && !requestHomePage()) return false;
    if (!syncHomeSkin_()) return false;
    if (!sendNum_(NextionObject::StateBits, stateBits)) return false;
    homeStateBits_ = stateBits;
    homeStateKnown_ = true;
    if (!firmwareUpdateScreenActive_ && currentPageKnown_ && isHomePageId_(currentPage_) &&
        homeNavigation_.needsSwitch()) {
        return requestHomePage();
    }
    return true;
}

bool NextionDriver::publishHomeAlarmBits(uint32_t alarmBits)
{
    if (!started_) return false;
    if (sleeping_) return false;
    return sendNum_(NextionObject::AlarmBits, alarmBits);
}

bool NextionDriver::isFullRowMenuLayout_() const
{
    // 7.0.0 5-inch/7-inch TFTs keep the 800x480 legacy widgets.
    // Unknown model => conservative layout; do not write hotspot-only values.
    return versionDetected_ && strcmp(displayVersion_, "7.0.0") == 0 &&
           identityDetected_ &&
           strncmp(displayIdentity_.compatibility, "NX4832K035", 10U) == 0;
}

bool NextionDriver::legacyAutoToggle_(HmiEvent& out) const
{
    // Version 6 auto toggles only Manual/Auto. A three-mode cycle would
    // accidentally select Winter, changing filtration behavior.
    if (!homeStateKnown_) return false;
    out.command = HmiCommandId::HomeOperatingModeSet;
    out.value = (homeStateBits_ & (1UL << HMI_HOME_STATE_AUTO_MODE)) != 0U ? 0U : 1U;
    return true;
}

bool NextionDriver::isLegacyV2() const
{
    return versionDetected_ && versionMajorEquals_(displayVersion_, 2U);
}

bool NextionDriver::publishV2Needles(const NextionV2NeedlePublish& publish)
{
    if (!started_ || !isLegacyV2()) return false;
    if (sleeping_) return false;

    bool ok = true;
    if (publish.ph) ok = sendInt_("vaPHNiddle", publish.phNeedle) && ok;
    if (publish.orp) ok = sendInt_("vaOrpNiddle", publish.orpNeedle) && ok;
    if (publish.psi) ok = sendNum_("vaPSINiddle", publish.psiNeedle) && ok;
    return ok;
}

bool NextionDriver::readNumberResponse_(uint32_t& value, uint16_t timeoutMs)
{
    value = 0U;
    if (!started_ || !cfg_.serial) return false;

    uint8_t frame[12]{};
    uint8_t len = 0U;
    uint8_t ffCount = 0U;
    const uint32_t start = millis();

    while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs) {
        while (cfg_.serial->available() > 0) {
            const int rb = cfg_.serial->read();
            if (rb < 0) break;
            const uint8_t b = (uint8_t)rb;

            if (b == NEXTION_FF) {
                ++ffCount;
                if (ffCount >= 3U) {
                    if (len >= 5U && frame[0] == NEXTION_RSP_NUMBER) {
                        value = (uint32_t)frame[1] |
                                ((uint32_t)frame[2] << 8) |
                                ((uint32_t)frame[3] << 16) |
                                ((uint32_t)frame[4] << 24);
                        return true;
                    }
                    len = 0U;
                    ffCount = 0U;
                }
                continue;
            }

            while (ffCount > 0U) {
                if (len < sizeof(frame)) frame[len++] = NEXTION_FF;
                --ffCount;
            }

            if (len < sizeof(frame)) {
                frame[len++] = b;
            } else {
                len = 0U;
                ffCount = 0U;
            }
        }
        delay(1);
    }

    return false;
}

bool NextionDriver::readTextResponse_(char* out, size_t outLen, uint16_t timeoutMs)
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    if (!started_ || !cfg_.serial) return false;

    char frame[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    uint8_t len = 0U;
    uint8_t ffCount = 0U;
    bool stringFrame = false;
    const uint32_t start = millis();

    while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs) {
        while (cfg_.serial->available() > 0) {
            const int rb = cfg_.serial->read();
            if (rb < 0) break;
            const uint8_t b = (uint8_t)rb;

            if (b == NEXTION_FF) {
                ++ffCount;
                if (ffCount >= 3U) {
                    if (stringFrame) {
                        frame[len] = '\0';
                        strncpy(out, frame, outLen - 1U);
                        out[outLen - 1U] = '\0';
                        return true;
                    }
                    len = 0U;
                    ffCount = 0U;
                    stringFrame = false;
                }
                continue;
            }

            if (ffCount > 0U) {
                len = 0U;
                ffCount = 0U;
                stringFrame = false;
            }

            if (!stringFrame) {
                if (b == NEXTION_RSP_STRING) {
                    stringFrame = true;
                    len = 0U;
                }
                continue;
            }

            if (len + 1U < sizeof(frame)) {
                frame[len++] = (char)b;
            } else {
                len = 0U;
                ffCount = 0U;
                stringFrame = false;
            }
        }
        delay(1);
    }

    return false;
}

bool NextionDriver::readNumber_(const char* expr, uint32_t& value, uint16_t timeoutMs)
{
    if (!started_ || !cfg_.serial || !expr || expr[0] == '\0') return false;

    while (cfg_.serial->available() > 0) {
        (void)cfg_.serial->read();
    }
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;

    if (!sendCmdFmt_("get %s", expr)) return false;
    return readNumberResponse_(value, timeoutMs);
}

bool NextionDriver::readText_(const char* expr, char* out, size_t outLen, uint16_t timeoutMs)
{
    if (!started_ || !cfg_.serial || !expr || expr[0] == '\0' || !out || outLen == 0U) return false;

    while (cfg_.serial->available() > 0) {
        (void)cfg_.serial->read();
    }
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;

    if (!sendCmdFmt_("get %s", expr)) return false;
    return readTextResponse_(out, outLen, timeoutMs);
}

bool NextionDriver::readConnectResponse_(char* out, size_t outLen, uint16_t timeoutMs)
{
    if (!out || outLen == 0U || !started_ || !cfg_.serial) return false;
    out[0] = '\0';

    size_t len = 0U;
    uint8_t ffCount = 0U;
    const uint32_t start = millis();
    while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs) {
        while (cfg_.serial->available() > 0) {
            const int rb = cfg_.serial->read();
            if (rb < 0) break;
            const uint8_t value = (uint8_t)rb;
            if (value == NEXTION_FF) {
                if (++ffCount >= 3U) {
                    if (len > 0U) {
                        out[len] = '\0';
                        if (strncmp(out, "comok ", 6U) == 0) return true;
                    }
                    len = 0U;
                    ffCount = 0U;
                }
                continue;
            }
            if (ffCount > 0U) {
                len = 0U;
                ffCount = 0U;
            }
            if (len + 1U >= outLen) {
                len = 0U;
                continue;
            }
            out[len++] = (char)value;
        }
        delay(1);
    }
    out[0] = '\0';
    return false;
}

bool NextionDriver::detectDisplayIdentity(uint16_t timeoutMs, bool force)
{
    if (identityDetected_ && !force) return true;
    if (!started_ || !cfg_.serial || sleeping_) return false;

    while (cfg_.serial->available() > 0) {
        (void)cfg_.serial->read();
    }
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;

    if (!sendCmd_("")) return false;
    delay(40);
    if (!sendCmd_("connect")) return false;

    char response[192]{};
    const uint16_t effectiveTimeout = timeoutMs != 0U ? timeoutMs : cfg_.displayIdentityReadTimeoutMs;
    HmiDisplayIdentity detected{};
    if (!readConnectResponse_(response, sizeof(response), effectiveTimeout) ||
        !parseNextionConnectResponse(response, detected)) {
        return false;
    }

    const bool refreshPresentation = !identityDetected_ ||
        strcmp(displayIdentity_.compatibility, detected.compatibility) != 0;
    displayIdentity_ = detected;
    identityDetected_ = true;
    if (refreshPresentation && versionDetected_) {
        presentation_.probe(displayVersion_, displayIdentity_.compatibility,
            [this](const char* expr, uint32_t& value, uint16_t timeout) {
                return readNumber_(expr, value, timeout);
            });
    }
    return true;
}

bool NextionDriver::detectDisplayVersion(uint16_t timeoutMs, bool force)
{
    if (versionDetected_ && !force) return true;

    char detected[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    const uint16_t effectiveTimeout = timeoutMs != 0U ? timeoutMs : cfg_.displayVersionReadTimeoutMs;
    if (!readText_(NextionObject::DisplayVersionExpr, detected, sizeof(detected), effectiveTimeout)) return false;
    if (!isVersionTextValid_(detected)) return false;

    const bool refreshPresentation = !versionDetected_ || strcmp(displayVersion_, detected) != 0;
    strncpy(displayVersion_, detected, sizeof(displayVersion_) - 1U);
    displayVersion_[sizeof(displayVersion_) - 1U] = '\0';
    versionDetected_ = true;
    // Probe on version discovery, including delayed discovery after boot/OTA.
    if (refreshPresentation || !homeNavigation_.dualHomeAvailable()) {
        homeNavigation_.probe(versionDetected_, displayVersion_,
            [this](const char* name, uint32_t& value, uint16_t timeout) {
                return readNumber_(name, value, timeout);
            });
    }
    if (refreshPresentation && identityDetected_) {
        presentation_.probe(displayVersion_, displayIdentity_.compatibility,
            [this](const char* expr, uint32_t& value, uint16_t timeout) {
                return readNumber_(expr, value, timeout);
            });
    }
    communicationDetected_ = true;
    return true;
}

bool NextionDriver::configureSleep(uint16_t noTouchSeconds, bool wakeOnTouch, bool wakeOnSerial)
{
    if (!started_ || (noTouchSeconds != 0U && noTouchSeconds < 3U)) return false;
    if (sleeping_ && !wakeFromSleep()) return false;
    bool ok = true;
    ok = sendCmdFmt_("thsp=%u", (unsigned)noTouchSeconds) && ok;
    ok = sendCmdFmt_("thup=%u", wakeOnTouch ? 1U : 0U) && ok;
    ok = sendCmdFmt_("usup=%u", wakeOnSerial ? 1U : 0U) && ok;
    ok = sendCmd_("ussp=0") && ok;
    ok = sendCmd_("wup=255") && ok;
    uint32_t applied = 0U;
    return ok && readNumber_("thsp", applied, 140U) && applied == noTouchSeconds;
}

bool NextionDriver::refreshSleepState(uint16_t timeoutMs)
{
    if (!started_) return false;
    uint32_t value = 0U;
    const uint16_t effectiveTimeout = timeoutMs != 0U ? timeoutMs : cfg_.displayVersionReadTimeoutMs;
    if (!readNumber_("sleep", value, effectiveTimeout)) return false;
    communicationDetected_ = true;
    sleeping_ = value != 0U;
    return true;
}

bool NextionDriver::restartDisplay()
{
    if (!started_ || !cfg_.serial || firmwareUpdateScreenActive_) return false;
    if (!sendCmd_("rest")) return false;
    cfg_.serial->flush();  // Ensure the command and three FF terminators left UART.
    // The Nextion reboots into its configured startup page and will
    // announce that page again. Clear only volatile render/page state:
    // 'rest' doesn't change the installed TFT or physical model.
    pageReady_ = false;
    currentPageKnown_ = false;
    homeStateKnown_ = false;
    configVisibilityMask_ = 0U;
    configVisibilityKnownMask_ = 0U;
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;
    sleeping_ = false;
    return true;
}

// HMI pages report logical IDs (Home=0, Config=10, Alarms=11) that are
// NOT their physical Nextion page numbers. Select stable symbolic names.
bool NextionDriver::restoreSavedPage_(uint8_t logicalPageId)
{
    if (isHomePageId_(logicalPageId)) return sendCmd_(
        homeNavigation_.homeCommand());
    if (isConfigPageId_(logicalPageId)) return sendCmd_("page pageCfgMenu");
    if (isAlarmPageId_(logicalPageId)) return sendCmd_("page pageAlarms");
    // A keyboard/other transient screen cannot be reconstructed from its
    // virtual ID; Home is a safe and supported recovery destination.
    return sendCmd_(homeNavigation_.homeCommand());
}

bool NextionDriver::showFirmwareUpdateScreen(bool remoteDisplay)
{
    if (!started_ || !cfg_.serial) return false;
    if (firmwareUpdateScreenActive_) return true;
    const uint8_t previousPage = currentPageKnown_ ? currentPage_ : cfg_.homePageId;
    if (!wakeFromSleep()) return false;
    delay(80U);
    const bool ok = NextionFirmwareUpdateOverlay::draw(
        displayIdentity_.compatibility, remoteDisplay,
        [this](const char* command) { return sendCmd_(command); });
    if (ok) {
        firmwareUpdateRestorePage_ = previousPage;
        firmwareUpdateScreenActive_ = true;
    } else {
        // A partial UART draw must never leave the old interface blank.
        (void)restoreSavedPage_(previousPage);
        currentPageKnown_ = false;
        pageReady_ = false;
    }
    return ok;
}

bool NextionDriver::restoreFirmwareUpdateScreen()
{
    if (!firmwareUpdateScreenActive_) return true;
    // Restore the logical Home/Config/Alarms destination by HMI page name:
    // reported logical codes are not Nextion physical page numbers.
    const bool ok = restoreSavedPage_(firmwareUpdateRestorePage_);
    firmwareUpdateScreenActive_ = false;
    currentPageKnown_ = false;
    pageReady_ = false;
    return ok;
}

bool NextionDriver::wakeFromSleep()
{
    if (!started_) return false;
    if (!sendCmd_("sleep=0")) return false;
    sleeping_ = false;
    return true;
}

bool NextionDriver::readRtc(HmiRtcDateTime& out, uint16_t timeoutMs)
{
    out = HmiRtcDateTime{};
    if (!started_) return false;

    uint32_t v = 0U;
    if (!readNumber_("rtc0", v, timeoutMs)) return false;
    out.year = (uint16_t)v;
    if (!readNumber_("rtc1", v, timeoutMs)) return false;
    out.month = (uint8_t)v;
    if (!readNumber_("rtc2", v, timeoutMs)) return false;
    out.day = (uint8_t)v;
    if (!readNumber_("rtc3", v, timeoutMs)) return false;
    out.hour = (uint8_t)v;
    if (!readNumber_("rtc4", v, timeoutMs)) return false;
    out.minute = (uint8_t)v;
    if (!readNumber_("rtc5", v, timeoutMs)) return false;
    out.second = (uint8_t)v;
    return true;
}

bool NextionDriver::writeRtc(const HmiRtcDateTime& value)
{
    if (!started_) return false;
    if (sleeping_) return false;

    bool ok = true;
    ok = sendCmdFmt_("rtc0=%u", (unsigned)value.year) && ok;
    ok = sendCmdFmt_("rtc1=%u", (unsigned)value.month) && ok;
    ok = sendCmdFmt_("rtc2=%u", (unsigned)value.day) && ok;
    ok = sendCmdFmt_("rtc3=%u", (unsigned)value.hour) && ok;
    ok = sendCmdFmt_("rtc4=%u", (unsigned)value.minute) && ok;
    ok = sendCmdFmt_("rtc5=%u", (unsigned)value.second) && ok;
    return ok;
}

bool NextionDriver::setConfigVisibility_(uint8_t bit, const char* objectName, bool visible)
{
    if (bit >= 23U || !objectName || objectName[0] == '\0') return false;
    const uint32_t bitMask = 1UL << bit;
    const bool wasKnown = (configVisibilityKnownMask_ & bitMask) != 0U;
    const bool wasVisible = (configVisibilityMask_ & bitMask) != 0U;
    if (wasKnown && wasVisible == visible) return true;

    if (!sendCmdFmt_("vis %s,%u", objectName, visible ? 1U : 0U)) return false;
    if (visible) configVisibilityMask_ |= bitMask;
    else configVisibilityMask_ &= ~bitMask;
    configVisibilityKnownMask_ |= bitMask;
    return true;
}

void NextionDriver::noteConfigPageNavigation_()
{
    // Navigation scripts can change visibility locally. Reapply every field
    // on the next render instead of trusting the previous screen's state.
    configVisibilityMask_ = 0U;
    configVisibilityKnownMask_ = 0U;
}

bool NextionDriver::updateConfigNavigation_(bool canBack, bool canValidate, bool alwaysVisible)
{
    return NextionConfigPresentation::updateNavigation(canBack, canValidate, alwaysVisible, isAlarmPage(),
        [this](uint8_t slot, const char* name, bool shown) { return setConfigVisibility_(slot, name, shown); },
        [this](const char* name, bool enabled) { return sendCmdFmt_("tsw %s,%u", name, enabled ? 1U : 0U); });
}

void NextionDriver::updateConfigPagination_(const ConfigMenuView& view)
{
    const bool native = isConfigPage() && !isAlarmPage() && presentation_.nativePagination();
    configVisibilityKnownMask_ &= ~((1UL << 3U) | (1UL << 4U));
    NextionConfigPresentation::update(view.pageIndex, view.pageCount, native, isFullRowMenuLayout_(),
        [this](const char* name, unsigned value) { (void)sendCmdFmt_("%s.val=%u", name, value); },
        [this](const char* name, bool shown) { (void)sendCmdFmt_("vis %s,%u", name, shown ? 1U : 0U); },
        [this](const char* name, bool enabled) { (void)sendCmdFmt_("tsw %s,%u", name, enabled ? 1U : 0U); },
        [this]() { (void)sendCmd_("click mDrawScroll,0"); });
}

bool NextionDriver::renderConfigMenu(const ConfigMenuView& view)
{
    if (!started_) return false;
    if (sleeping_) return false;
    if (!pageReady_) return false;
    const uint32_t now = millis();
    if (cfg_.minRenderGapMs > 0 && (uint32_t)(now - lastRenderMs_) < cfg_.minRenderGapMs) {
        return false;
    }

    const bool threeDMenu = isFullRowMenuLayout_();
    const bool fullRowMenu = threeDMenu;
    if (threeDMenu) (void)sendCmd_("vis tLoading,0");
    (void)sendText_("tPath", view.breadcrumb);
    if (fullRowMenu)
        (void)sendCmdFmt_("vaCfgEdit.val=%u",
                          view.mode == ConfigMenuMode::Edit ? 1U : 0U);
    // Keep captioned 3D icons visible even while unavailable, but never
    // make an unavailable action touchable. No behavior change for TFT 6.0.0.
    (void)setConfigVisibility_(0U, "bHome", threeDMenu || view.canHome);
    (void)sendCmdFmt_("tsw bHome,%u", view.canHome ? 1U : 0U);
    (void)updateConfigNavigation_(view.canBack, view.canValidate, fullRowMenu);
    updateConfigPagination_(view);
    (void)sendCmdFmt_("vaCtxRef.val=%lu", (unsigned long)view.contextRef);

    for (uint8_t i = 0; i < ConfigMenuModel::RowsPerPage; ++i) {
        char leftObj[8]{};
        char rightObj[8]{};
        char rowButtonObj[8]{};
        char editTypeObj[16]{};
        snprintf(leftObj, sizeof(leftObj), "tL%u", (unsigned)i);
        snprintf(rightObj, sizeof(rightObj), "tV%u", (unsigned)i);
        snprintf(rowButtonObj, sizeof(rowButtonObj), "bR%u", (unsigned)i);
        snprintf(editTypeObj, sizeof(editTypeObj), "vaEditType%u", (unsigned)i);

        const ConfigMenuRowView& row = view.rows[i];
        const bool alarmRow = isAlarmRowKey_(row.key);
        const bool alarmCritical = alarmRow && row.visible && strcmp(row.value, "f") == 0;
        const bool alarmLatchOk = alarmRow && row.visible && strcmp(row.value, "o") == 0;
        const bool showSwitch = !alarmRow &&
                                row.visible &&
                                row.valueVisible &&
                                row.widget == ConfigMenuWidget::Switch;
        bool showValue = row.visible && row.valueVisible;
        bool showRowButton = row.visible &&
                             view.mode == ConfigMenuMode::Browse &&
                             row.valueVisible && (row.canEdit || row.canEnter);
        bool leftTouchable = row.visible && view.mode == ConfigMenuMode::Browse;
        if (fullRowMenu) {
            // bR is a single transparent hotspot covering the whole 7.0.0 row.
            // In Edit mode it delegates to tV's existing keyboard/switch handler.
            showRowButton = row.visible &&
                ((view.mode == ConfigMenuMode::Browse && (row.canEnter || row.canEdit)) ||
                 (view.mode == ConfigMenuMode::Edit && row.valueVisible && row.editable));
            leftTouchable = false; // prevent duplicate events under the hotspot
        }
        if (alarmRow) {
            showValue = alarmCritical || alarmLatchOk;
            showRowButton = fullRowMenu ? (alarmLatchOk && row.editable) : alarmLatchOk;
            leftTouchable = fullRowMenu ? false : showRowButton;
        }
        uint8_t editType = row.editType;
        if (editType > 3U) editType = 0U;
        if (!row.visible || !row.valueVisible || !row.editable) editType = 0U;

        const uint8_t visibilityBit = (uint8_t)(5U + (i * 3U));
        (void)setConfigVisibility_(visibilityBit, leftObj, row.visible);
        (void)sendCmdFmt_("tsw %s,%u", leftObj, leftTouchable ? 1U : 0U);
        (void)setConfigVisibility_((uint8_t)(visibilityBit + 1U), rightObj, showValue);
        (void)setConfigVisibility_((uint8_t)(visibilityBit + 2U), rowButtonObj, showRowButton);
        (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
        if (alarmRow) {
            const uint32_t leftBco = alarmCritical ? 53925U : (alarmLatchOk ? 64520U : 12710U);
            (void)sendCmdFmt_("%s.bco=%lu", leftObj, (unsigned long)leftBco);
            if (showValue) {
                (void)sendCmdFmt_("%s.bco=%lu", rightObj, (unsigned long)(alarmCritical ? 53925U : 64520U));
            }
            if (alarmLatchOk) {
                // Only legacy 6.0.0 uses a painted row arrow; 7.0.0 uses a hotspot.
                if (!threeDMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U);
            }
        }
        (void)sendCmdFmt_("%s.val=%u", editTypeObj, (unsigned)editType);
        if (!showValue) {
            (void)sendCmdFmt_("tsw %s,0", rightObj);
            (void)sendCmdFmt_("%s.val=0", rightObj);
        }
        if (!row.visible) {
            continue;
        }

        char paddedLabel[64]{};
        snprintf(paddedLabel, sizeof(paddedLabel), " %s", row.label);
        (void)sendText_(leftObj, paddedLabel);
        if (!row.valueVisible) continue;

        if (showSwitch) {
            const bool on = (strcmp(row.value, "ON") == 0);
            (void)sendCmdFmt_("tsw %s,1", rightObj);
            (void)sendCmdFmt_("%s.val=%u", rightObj, on ? 1U : 0U);
            (void)sendText_(rightObj, on ? "ON" : "OFF");
            continue;
        }

        char displayVal[64]{};
        snprintf(displayVal, sizeof(displayVal), "%s%s", row.value, row.dirty ? " *" : "");
        (void)sendCmdFmt_("tsw %s,%u", rightObj, row.editable ? 1U : 0U);
        (void)sendCmdFmt_("%s.val=0", rightObj);
        (void)sendText_(rightObj, displayVal);
    }

    lastRenderMs_ = now;
    return true;
}

bool NextionDriver::refreshConfigMenuValues(const ConfigMenuView& view)
{
    if (!started_ || !pageReady_) return false;
    if (sleeping_) return false;
    // A keyboard return or navigation invalidates the whole page, so a
    // values-only reply must also restore labels, buttons and visibility.
    if (configVisibilityKnownMask_ == 0U) return renderConfigMenu(view);
    const bool fullRowMenu = isFullRowMenuLayout_();
    if (fullRowMenu)
        (void)sendCmdFmt_("vaCfgEdit.val=%u",
                          view.mode == ConfigMenuMode::Edit ? 1U : 0U);
    (void)updateConfigNavigation_(view.canBack, view.canValidate, fullRowMenu);
    updateConfigPagination_(view);
    (void)sendCmdFmt_("vaCtxRef.val=%lu", (unsigned long)view.contextRef);

    for (uint8_t i = 0; i < ConfigMenuModel::RowsPerPage; ++i) {
        const ConfigMenuRowView& row = view.rows[i];
        const bool alarmRow = isAlarmRowKey_(row.key);
        const bool alarmCritical = alarmRow && row.visible && strcmp(row.value, "f") == 0;
        const bool alarmLatchOk = alarmRow && row.visible && strcmp(row.value, "o") == 0;
        bool showValue = row.visible && row.valueVisible;
        bool showRowButton = row.visible &&
                             view.mode == ConfigMenuMode::Browse &&
                             row.valueVisible && (row.canEdit || row.canEnter);
        if (fullRowMenu) {
            showRowButton = row.visible &&
                ((view.mode == ConfigMenuMode::Browse && (row.canEnter || row.canEdit)) ||
                 (view.mode == ConfigMenuMode::Edit && row.valueVisible && row.editable));
        }
        if (alarmRow) {
            showValue = alarmCritical || alarmLatchOk;
            showRowButton = fullRowMenu ? (alarmLatchOk && row.editable) : alarmLatchOk;
        }

        char leftObj[8]{};
        char rowButtonObj[8]{};
        snprintf(leftObj, sizeof(leftObj), "tL%u", (unsigned)i);
        snprintf(rowButtonObj, sizeof(rowButtonObj), "bR%u", (unsigned)i);
        const uint8_t visibilityBit = (uint8_t)(5U + (i * 3U));
        if (fullRowMenu) {
            // In-place value refreshes must restore full-row touch as well.
            (void)setConfigVisibility_((uint8_t)(visibilityBit + 2U), rowButtonObj, showRowButton);
            (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            (void)sendCmdFmt_("tsw %s,0", leftObj);
        }

        if (alarmRow) {
            const uint32_t leftBco = alarmCritical ? 53925U : (alarmLatchOk ? 64520U : 12710U);
            (void)sendCmdFmt_("%s.bco=%lu", leftObj, (unsigned long)leftBco);
            (void)setConfigVisibility_((uint8_t)(visibilityBit + 2U), rowButtonObj, showRowButton);
            (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            if (alarmLatchOk) {
                if (!fullRowMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U);
            }
        }

        char editTypeObj[16]{};
        snprintf(editTypeObj, sizeof(editTypeObj), "vaEditType%u", (unsigned)i);
        uint8_t editType = row.editType;
        if (editType > 3U) editType = 0U;
        if (!row.visible || !row.valueVisible || !row.editable) editType = 0U;
        (void)sendCmdFmt_("%s.val=%u", editTypeObj, (unsigned)editType);
        if (!row.visible || !showValue) {
            char rightObjHidden[8]{};
            snprintf(rightObjHidden, sizeof(rightObjHidden), "tV%u", (unsigned)i);
            (void)setConfigVisibility_((uint8_t)(visibilityBit + 1U), rightObjHidden, false);
            (void)sendCmdFmt_("tsw %s,0", rightObjHidden);
            continue;
        }

        char rightObj[8]{};
        snprintf(rightObj, sizeof(rightObj), "tV%u", (unsigned)i);
        (void)setConfigVisibility_((uint8_t)(visibilityBit + 1U), rightObj, true);
        if (alarmRow && showValue) {
            (void)sendCmdFmt_("%s.bco=%lu", rightObj, (unsigned long)(alarmCritical ? 53925U : 64520U));
        }

        if (row.widget == ConfigMenuWidget::Switch) {
            const bool on = (strcmp(row.value, "ON") == 0);
            (void)sendCmdFmt_("tsw %s,1", rightObj);
            (void)sendCmdFmt_("%s.val=%u", rightObj, on ? 1U : 0U);
            (void)sendText_(rightObj, on ? "ON" : "OFF");
            continue;
        }

        char displayVal[64]{};
        snprintf(displayVal, sizeof(displayVal), "%s%s", row.value, row.dirty ? " *" : "");
        (void)sendCmdFmt_("tsw %s,%u", rightObj, row.editable ? 1U : 0U);
        (void)sendCmdFmt_("%s.val=0", rightObj);
        (void)sendText_(rightObj, displayVal);
    }

    return true;
}

bool NextionDriver::parseCustomFrame_(const uint8_t* frame, uint8_t len, HmiEvent& out)
{
    if (!frame || len == 0) return false;

    const uint8_t opcode = frame[0];
    const uint8_t* payload = frame + 1;
    const uint8_t payloadLen = (len > 0U) ? (uint8_t)(len - 1U) : 0U;

    switch (opcode) {
        case NEXTION_CMD_PAGE: {
            if (payloadLen < 1U) return false;
            uint32_t contextRef = 0U;
            if (payloadLen >= 5U) {
                contextRef = (uint32_t)payload[1] |
                             ((uint32_t)payload[2] << 8) |
                             ((uint32_t)payload[3] << 16) |
                             ((uint32_t)payload[4] << 24);
            }
            // Returning from the keyboard can send a PAGE frame for the
            // *same* page with a context. It still needs to restore the
            // authoritative ConfigMenuModel state on Flow.io via UDP.
            const bool restoreContext = contextRef != 0U &&
                                        isMenuPageId_(payload[0]);
            const bool emitted = handlePageId_(payload[0], true, out);
            if (restoreContext) {
                out.type = HmiEventType::ConfigEnter;
                out.pageId = payload[0];
            }
            if (out.type == HmiEventType::ConfigEnter)
                out.contextRef = contextRef;
            return emitted || restoreContext;
        }

        case NEXTION_CMD_NAV:
            if (payloadLen < 1U) return false;
            switch (payload[0]) {
                case NAV_HOME:
                    out.type = HmiEventType::Home;
                    return true;
                case NAV_BACK:
                    noteConfigPageNavigation_();
                    out.type = HmiEventType::Back;
                    return true;
                case NAV_VALIDATE:
                    noteConfigPageNavigation_();
                    out.type = HmiEventType::Validate;
                    return true;
                case NAV_NEXT:
                    noteConfigPageNavigation_();
                    out.type = HmiEventType::NextPage;
                    return true;
                case NAV_PREV:
                    noteConfigPageNavigation_();
                    out.type = HmiEventType::PrevPage;
                    return true;
                case NAV_CONFIG_EXIT:
                    pageReady_ = false;
                    out.type = HmiEventType::ConfigExit;
                    return true;
                default:
                    return false;
            }

        case NEXTION_CMD_ROW_ACTIVATE:
            if (payloadLen < 1U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowActivate;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_TOGGLE:
            if (payloadLen < 1U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowToggle;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_CYCLE:
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowCycle;
            out.row = payload[0];
            out.direction = (payload[1] == 0U || payload[1] == 0xFFU) ? -1 : 1;
            return true;

        case NEXTION_CMD_ROW_EDIT:
            if (payloadLen < 1U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowEdit;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_SET_TEXT: {
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            noteConfigPageNavigation_();
            out.type = HmiEventType::RowSetText;
            out.row = payload[0];
            const uint8_t textLen = (uint8_t)(payloadLen - 1U);
            const uint8_t copyLen = (textLen < sizeof(out.text) - 1U) ? textLen : (uint8_t)(sizeof(out.text) - 1U);
            memcpy(out.text, payload + 1, copyLen);
            out.text[copyLen] = '\0';
            return true;
        }

        case NEXTION_CMD_ROW_SET_SLIDER:
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowSetSlider;
            out.row = payload[0];
            if (payloadLen >= 5U) {
                float value = 0.0f;
                memcpy(&value, payload + 1, sizeof(value));
                out.sliderValue = value;
            } else {
                out.sliderValue = (float)payload[1];
            }
            return true;

        case NEXTION_CMD_HOME_ACTION:
            if (payloadLen < 1U) return false;
            out.type = HmiEventType::Command;
            out.value = (payloadLen >= 2U) ? payload[1] : 1U;
            switch (payload[0]) {
                case HOME_ACTION_FILTRATION:
                    out.command = (payloadLen >= 2U) ? HmiCommandId::HomeFiltrationSet : HmiCommandId::HomeFiltrationToggle;
                    return true;
                case HOME_ACTION_AUTO_MODE:
                    if (payloadLen >= 2U) {
                        // 6.0.0 used 0/1 (Manual/Auto); 7.0.0 may use 0/1/2.
                        out.command = HmiCommandId::HomeOperatingModeSet;
                        return true;
                    }
                    if (isFullRowMenuLayout_()) {
                        out.command = HmiCommandId::HomeOperatingModeCycle;
                        return true;
                    }
                    return legacyAutoToggle_(out);
                case HOME_ACTION_SYNC:
                    out.command = HmiCommandId::HomeSyncRequest;
                    return true;
                case HOME_ACTION_CONFIG_OPEN:
                    out.command = HmiCommandId::HomeConfigOpen;
                    return true;
                case HOME_ACTION_PH_PUMP:
                    out.command = (payloadLen >= 2U) ? HmiCommandId::HomePhPumpSet : HmiCommandId::HomePhPumpToggle;
                    return true;
                case HOME_ACTION_ORP_PUMP:
                    out.command = (payloadLen >= 2U) ? HmiCommandId::HomeOrpPumpSet : HmiCommandId::HomeOrpPumpToggle;
                    return true;
                case HOME_ACTION_PH_PUMP_TOGGLE:
                    out.command = HmiCommandId::HomePhPumpToggle;
                    return true;
                case HOME_ACTION_ORP_PUMP_TOGGLE:
                    out.command = HmiCommandId::HomeOrpPumpToggle;
                    return true;
                case HOME_ACTION_FILTRATION_TOGGLE:
                    out.command = HmiCommandId::HomeFiltrationToggle;
                    return true;
                case HOME_ACTION_AUTO_MODE_TOGGLE:
                    if (isFullRowMenuLayout_()) {
                        out.command = HmiCommandId::HomeOperatingModeCycle;
                        return true;
                    }
                    return legacyAutoToggle_(out);
                case HOME_ACTION_ORP_AUTO_MODE_TOGGLE:
                case HOME_ACTION_PH_AUTO_MODE_TOGGLE:
                    // Retired independent ORP/pH auto controls have no safe
                    // equivalent in the unified Manual/Auto/Winter pool mode.
                    // Never forward the old wire IDs (6/7) as new commands.
                    return false;
                case HOME_ACTION_WINTER_MODE_TOGGLE:
                    if (isFullRowMenuLayout_()) {
                        out.command = HmiCommandId::HomeWinterModeSelect;
                        return true;
                    }
                    // Older TFTs display Winter as a toggle. Switching out
                    // of Winter returns to Manual, never changes to Auto.
                    if (!homeStateKnown_) return false;
                    if ((homeStateBits_ & (1UL << HMI_HOME_STATE_WINTER_MODE)) != 0U) {
                        out.command = HmiCommandId::HomeOperatingModeSet;
                        out.value = 0U;
                    } else {
                        out.command = HmiCommandId::HomeWinterModeSelect;
                    }
                    return true;
                case HOME_ACTION_LIGHTS_TOGGLE:
                    out.command = HmiCommandId::HomeLightsToggle;
                    return true;
                case HOME_ACTION_ROBOT_TOGGLE:
                    out.command = HmiCommandId::HomeRobotToggle;
                    return true;
                case HOME_ACTION_HEATER_TOGGLE:
                    out.command = HmiCommandId::HomeHeaterToggle;
                    return true;
                case HOME_ACTION_FILLING_TOGGLE:
                    out.command = HmiCommandId::HomeFillingToggle;
                    return true;
                case HOME_ACTION_ANIM_CAPABILITIES:
                    homeNavigation_.reportActive(out.value == 1U);
                    out.command = HmiCommandId::HomeAnimCapabilities;
                    return true;
                case HOME_ACTION_DISPLAY_WIFI_FACTORY_RESET:
                    out.command = HmiCommandId::DisplayWifiFactoryReset;
                    return true;
                default:
                    return false;
            }

        default:
            return false;
    }
}

bool NextionDriver::handlePageId_(uint8_t pageId, bool emitEvents, HmiEvent& out)
{
    const bool wasKnown = currentPageKnown_;
    const uint8_t prevPage = currentPage_;
    const bool wasConfigPage = pageReady_;

    currentPageKnown_ = true;
    currentPage_ = pageId;
    pageReady_ = isMenuPageId_(pageId);
    // Only older dual-home HMIs require a redirect after native navigation.
    if (homeNavigation_.legacyReturnNeedsRedirect(
            isHomePageId_(pageId) && wasKnown && !isHomePageId_(prevPage), emitEvents)) {
        (void)requestHomePage();
    }

    if (!emitEvents) return false;
    const bool pageChanged = (!wasKnown || prevPage != pageId);
    if (pageChanged) {
        configVisibilityMask_ = 0U;
        // Returning from a keyboard recreates the menu with HMI defaults.
        // Neither visible nor hidden states from the previous page are known.
        configVisibilityKnownMask_ = 0U;
    }
    if (pageReady_ && !wasConfigPage) {
        out.type = HmiEventType::ConfigEnter;
        out.pageId = pageId;
        return true;
    }
    if (!pageReady_ && wasConfigPage) {
        out.type = HmiEventType::ConfigExit;
        out.pageId = pageId;
        return true;
    }
    if (isHomePageId_(pageId) && pageChanged) {
        out.type = HmiEventType::Home;
        out.pageId = pageId;
        return true;
    }
    if (pageChanged) {
        out.type = HmiEventType::Page;
        out.pageId = pageId;
        return true;
    }
    return false;
}

bool NextionDriver::isHomePageId_(uint8_t pageId) const
{
    return pageId == cfg_.homePageId || pageId == cfg_.homePageAliasId;
}

bool NextionDriver::isConfigPageId_(uint8_t pageId) const
{
    return pageId == cfg_.configPageId || pageId == cfg_.configPageAliasId;
}

bool NextionDriver::isAlarmPageId_(uint8_t pageId) const
{
    return pageId == cfg_.alarmPageId || pageId == cfg_.alarmPageAliasId;
}

bool NextionDriver::isMenuPageId_(uint8_t pageId) const
{
    return isConfigPageId_(pageId) || isAlarmPageId_(pageId);
}

void NextionDriver::emitDebug_(const char* kind, const uint8_t* data, uint8_t len) const
{
    if (debugCallback_) debugCallback_(debugCtx_, kind, data, len);
}

bool NextionDriver::pollEvent(HmiEvent& out)
{
    out = HmiEvent{};
    if (!started_ || !cfg_.serial) return false;

    while (cfg_.serial->available() > 0) {
        const int rb = cfg_.serial->read();
        if (rb < 0) break;
        const uint8_t b = (uint8_t)rb;

        if (pageResponseActive_) {
            pageResponseBuf_[pageResponseLen_++] = b;
            if (pageResponseLen_ >= PageResponseBufSize) {
                const bool valid = pageResponseBuf_[1] == NEXTION_FF &&
                                   pageResponseBuf_[2] == NEXTION_FF &&
                                   pageResponseBuf_[3] == NEXTION_FF;
                const uint8_t pageId = NextionPagePolicy::nativePage35V7(
                    homeNavigation_.logicalPage(pageResponseBuf_[0], cfg_.homePageId),
                    displayIdentity_, versionDetected_ ? displayVersion_ : nullptr);
                pageResponseActive_ = false;
                pageResponseLen_ = 0U;
                emitDebug_(valid ? "page-rx" : "page-drop", pageResponseBuf_, PageResponseBufSize);
                if (valid && handlePageId_(pageId, true, out)) {
                    return true;
                }
                if (!valid) emitDebug_("page-drop", pageResponseBuf_, PageResponseBufSize);
            }
            continue;
        }

        if (touchResponseActive_) {
            touchResponseBuf_[touchResponseLen_++] = b;
            if (touchResponseLen_ >= TouchResponseBufSize) {
                const bool valid = touchResponseBuf_[3] == NEXTION_FF &&
                                   touchResponseBuf_[4] == NEXTION_FF &&
                                   touchResponseBuf_[5] == NEXTION_FF;
                touchResponseActive_ = false;
                touchResponseLen_ = 0U;
                if (valid) {
                    emitDebug_("touch", touchResponseBuf_, TouchResponseBufSize);
                } else {
                    emitDebug_("touch-drop", touchResponseBuf_, TouchResponseBufSize);
                }
            }
            continue;
        }

        if (customFrameActive_) {
            if (customExpectedLen_ == 0U) {
                if (b == 0U || b > CustomRxBufSize) {
                    emitDebug_("custom-len-drop", &b, 1U);
                    customFrameActive_ = false;
                    customExpectedLen_ = 0U;
                    customLen_ = 0U;
                    continue;
                }
                customExpectedLen_ = b;
                customLen_ = 0U;
                continue;
            }

            customBuf_[customLen_++] = b;
            if (customLen_ >= customExpectedLen_) {
                const uint8_t frameLen = customExpectedLen_;
                emitDebug_("custom-rx", customBuf_, frameLen);
                const bool parsed = parseCustomFrame_(customBuf_, customExpectedLen_, out);
                customFrameActive_ = false;
                customExpectedLen_ = 0U;
                customLen_ = 0U;
                if (parsed) return true;
                emitDebug_("custom-drop", customBuf_, frameLen);
            }
            continue;
        }

        if (b == NEXTION_CUSTOM_START) {
            customFrameActive_ = true;
            customExpectedLen_ = 0U;
            customLen_ = 0U;
            continue;
        }

        if (b == NEXTION_RSP_PAGE) {
            pageResponseActive_ = true;
            pageResponseLen_ = 0U;
            continue;
        }

        if (b == NEXTION_RSP_TOUCH) {
            touchResponseActive_ = true;
            touchResponseLen_ = 0U;
            continue;
        }

        if (b == NEXTION_RSP_SLEEP) {
            sleeping_ = true;
            out.type = HmiEventType::DisplaySleep;
            return true;
        }

        if (b == NEXTION_RSP_WAKE) {
            sleeping_ = false;
            // Replay the complete Home load script, not just the live values.
            // The page report will re-establish Home and trigger a full sync.
            if (NextionPagePolicy::needsHomeReloadAfterWake(
                    isHomePage(), firmwareUpdateScreenActive_, displayIdentity_,
                    versionDetected_ ? displayVersion_ : nullptr)) {
                (void)requestHomePage();
            }
            out.type = HmiEventType::DisplayWake;
            return true;
        }
    }

    return false;
}
