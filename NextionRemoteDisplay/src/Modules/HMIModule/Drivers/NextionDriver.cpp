#include "../../../../../shared/hmi/NextionWireConstants.h"
/**
 * @file NextionDriver.cpp
 * @brief Implementation file.
 */

#include "Modules/HMIModule/Drivers/NextionDriver.h"
#include "../../../../../shared/hmi/NextionFirmwareUpdateOverlay.h"
#include "../../../../../shared/hmi/NextionHomeSkin.h"
#include "../../../../../shared/hmi/NextionPagePolicy.h"
#include "../../../../../shared/hmi/NextionUart.h"
#include "../../../../../shared/hmi/NextionTftUpload.h"
#include "../../../../../shared/hmi/NextionBaudDiscovery.h"
#include "Modules/HMIModule/Drivers/NextionDisplayIdentity.h"

#include <stdarg.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {


static constexpr uint8_t HOME_ACTION_ORP_AUTO_MODE_TOGGLE = 11;
static constexpr uint8_t HOME_ACTION_PH_AUTO_MODE_TOGGLE = 12;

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
    return NextionUart::send(*cfg_.serial, cmd);
}

bool NextionDriver::setNumericValue(const char* objectName, uint32_t value)
{
    if (!started_ || sleeping_) return false;
    return sendNum_(objectName, value);
}

bool NextionDriver::uploadFirmware(size_t imageSize, HmiFirmwareReadCallback read, void* readCtx)
{
    // Keep the previously validated baud rate and 4096-byte ACK protocol.
    static constexpr uint32_t UploadBaud = NextionTftUpload::UploadBaud;
    static constexpr size_t UploadPacketSize = NextionTftUpload::PacketSize;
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
    const uint32_t detectedBaud = NextionBaudDiscovery::find(cfg_.baud,
        [this](uint32_t baud) {
            return NextionBaudDiscovery::probe(*cfg_.serial, baud,
                [this](uint32_t rate) { cfg_.serial->updateBaudRate(rate); },
                [this](const char* command) { (void)sendCmd_(command); });
        });
    cfg_.serial->updateBaudRate(cfg_.baud);
    const auto startResult = NextionTftUpload::start(
        *cfg_.serial, imageSize, detectedBaud ? detectedBaud : cfg_.baud, UploadBaud,
        [this](uint32_t baud) { cfg_.serial->updateBaudRate(baud); },
        [this](const char* command) { return sendCmd_(command); },
        lastUploadCommandBaud_);
    const bool uploadReady = startResult == NextionTftUpload::StartResult::Ok;
    if (!uploadReady) {
        uploadFailure_ = startResult == NextionTftUpload::StartResult::CommandFailed
            ? "tft_uart_whmi_command_failed" : "tft_uart_initial_ack_timeout";
    }
    if (!uploadReady) {
        cfg_.serial->updateBaudRate(cfg_.baud);
        delete[] packet;
        return false;
    }

    size_t offset = 0U;
    size_t pending = 0U;
    bool ok = true;
    while (offset < imageSize) {
        const size_t chunkSize = (imageSize - offset < UploadPacketSize)
                                     ? imageSize - offset : UploadPacketSize;
        if (offset > 0U && !read(readCtx, packet, chunkSize, 10000U)) {
            uploadFailure_ = "tft_uart_packet_read_failed";
            ok = false;
            break;
        }
        const auto result = NextionTftUpload::transfer(*cfg_.serial, packet, chunkSize, pending);
        if (result != NextionTftUpload::TransferResult::Ok) {
            uploadFailure_ = result == NextionTftUpload::TransferResult::AckTimeout
                ? "tft_uart_packet_ack_timeout" : "tft_uart_packet_write_failed";
            ok = false;
            break;
        }
        offset += chunkSize;
        // Acknowledge intermediate blocks before fetching more network data.
        if (offset < imageSize) {
            if (!NextionTftUpload::acknowledgePacket(*cfg_.serial)) {
                uploadFailure_ = "tft_uart_packet_ack_timeout";
                ok = false;
                break;
            }
            pending = 0U;
        }
    }
    delete[] packet;
    if (ok) {
        const auto result = NextionTftUpload::finish(*cfg_.serial, pending, cfg_.baud,
            [this](uint32_t baud) { cfg_.serial->updateBaudRate(baud); });
        if (result != NextionTftUpload::FinishResult::Ok) {
            uploadFailure_ = result == NextionTftUpload::FinishResult::AckTimeout
                ? "tft_uart_packet_ack_timeout" : "tft_uart_ready_timeout";
            ok = false;
        }
    } else {
        cfg_.serial->updateBaudRate(cfg_.baud);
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
    return cfg_.serial && NextionTftUpload::waitByte(*cfg_.serial, 0x05, timeoutMs);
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

bool NextionDriver::isFullRowMenuLayout_() const
{
    // 7.0.0 5-inch/7-inch TFTs keep the 800x480 legacy widgets.
    // Unknown model => conservative layout; do not write hotspot-only values.
    return identityDetected_ &&
           NextionPagePolicy::fullRowMenu(displayIdentity_, versionDetected_ ? displayVersion_ : nullptr);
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

#define FLOWIO_NEXTION_REMOTE_DRIVER
#include "../../../../../shared/hmi/NextionDriverUart.inc"
#undef FLOWIO_NEXTION_REMOTE_DRIVER
