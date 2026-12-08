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

void NextionDriver::tick(uint32_t nowMs)
{
    if (bootHomePending_ && !sleeping_ && !firmwareUpdateScreenActive_ &&
        (uint32_t)(nowMs - bootHomeStartedMs_) >= 5000U) {
        (void)requestHomePage();
    }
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
    resetReceiveState_();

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
    const uint32_t detectedBaud = NextionBaudDiscovery::discover(*cfg_.serial, cfg_.baud,
        [this](uint32_t rate) { cfg_.serial->updateBaudRate(rate); },
        [this](const char* command) { return sendCmd_(command); });
    cfg_.serial->updateBaudRate(cfg_.baud);
    NextionTftUpload::Session session;
    if (!session.begin(*cfg_.serial, imageSize, detectedBaud ? detectedBaud : cfg_.baud, UploadBaud,
        [this](uint32_t baud) { cfg_.serial->updateBaudRate(baud); },
        [this](const char* command) { return sendCmd_(command); }, lastUploadCommandBaud_)) {
        uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
        cfg_.serial->updateBaudRate(cfg_.baud);
        delete[] packet;
        invalidateDisplayIdentity_();
        homeNavigation_.reset(true);
        invalidatePageState_();
        return false;
    }

    size_t offset = 0U;
    bool ok = true;
    while (offset < imageSize) {
        const size_t chunkSize = (imageSize - offset < UploadPacketSize)
                                     ? imageSize - offset : UploadPacketSize;
        if (offset > 0U && !read(readCtx, packet, chunkSize, 10000U)) {
            uploadFailure_ = "tft_uart_packet_read_failed";
            ok = false;
            break;
        }
        if (!session.write(*cfg_.serial, packet, chunkSize)) {
            uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
            ok = false;
            break;
        }
        offset += chunkSize;
        // ACK before requesting another network packet.
        if (offset < imageSize && !session.acknowledgeIntermediate(*cfg_.serial)) {
            uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
            ok = false;
            break;
        }
    }
    delete[] packet;
    if (ok) {
        ok = session.complete(*cfg_.serial, cfg_.baud,
            [this](uint32_t baud) { cfg_.serial->updateBaudRate(baud); });
        if (!ok) uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
    } else {
        cfg_.serial->updateBaudRate(cfg_.baud);
    }
    invalidateDisplayIdentity_();
    homeNavigation_.reset(true);
    invalidatePageState_();
    if (ok) uploadFailure_ = nullptr;
    return ok;
}



void NextionDriver::cacheHomeSkin(uint32_t stateBits)
{
    homeNavigation_.cacheStateBits(stateBits);
}

bool NextionDriver::syncCachedHomeSkin()
{
    return started_ && !sleeping_ && !firmwareUpdateScreenActive_ && syncHomeSkin_();
}

bool NextionDriver::restartDisplay()
{
    if (!started_ || !cfg_.serial || firmwareUpdateScreenActive_) return false;
    if (!sendCmd_("rest")) return false;
    cfg_.serial->flush();  // Ensure the command and three FF terminators left UART.
    // The Nextion reboots into its configured startup page and will
    // announce that page again. Clear only volatile render/page state:
    // 'rest' doesn't change the installed TFT or physical model.
    invalidatePageState_();
    homeStateKnown_ = false;
    resetReceiveState_();
    sleeping_ = false;
    return true;
}

// HMI pages report logical IDs (Home=0, Config=10, Alarms=11) that are
// NOT their physical Nextion page numbers. Select stable symbolic names.

#define FLOWIO_NEXTION_REMOTE_DRIVER
#include "../../../../../shared/hmi/NextionDriverUart.inc"
#undef FLOWIO_NEXTION_REMOTE_DRIVER

