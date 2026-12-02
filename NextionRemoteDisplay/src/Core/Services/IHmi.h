#pragma once
/**
 * @file IHmi.h
 * @brief HMI service interface.
 */

#include <stddef.h>
#include <stdint.h>
#include "../../../../shared/hmi/HmiDisplayIdentity.h"

enum class HmiLedCondition : uint8_t {
    AlarmActive = 0,
    DomainSlotError,
    CaptivePortalActive,
    OtaInProgress,
    NetworkLost,
    Booting,
    Count
};

enum class HmiLedDisplayState : uint8_t {
    AlarmActive,
    DomainSlotError,
    CaptivePortalActive,
    OtaInProgress,
    NetworkLost,
    Booting,
    Normal
};

enum class HmiLedAnimation : uint8_t {
    Solid,
    Breathe,
    Blink,
    FastBlink,
    Pulse
};

struct HmiRtcDateTime {
    uint16_t year = 0;
    uint8_t month = 0;
    uint8_t day = 0;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
};

struct HmiStatusLedState {
    bool enabled = true;
    bool blinkEnabled = false;
    uint8_t red = 0;
    uint8_t green = 0;
    uint8_t blue = 255;
    uint8_t brightness = 96;
    uint16_t blinkOnMs = 250;
    uint16_t blinkOffMs = 250;
};

using HmiFirmwareReadCallback = bool (*)(void* ctx,
                                         uint8_t* out,
                                         size_t len,
                                         uint32_t timeoutMs);

struct HmiService {
    bool (*requestRefresh)(void* ctx);
    bool (*openConfigHome)(void* ctx);
    bool (*openConfigModule)(void* ctx, const char* module);
    bool (*buildConfigMenuJson)(void* ctx, char* out, size_t outLen);
    bool (*setLedPage)(void* ctx, uint8_t page);
    uint8_t (*getLedPage)(void* ctx);
    bool (*setStatusLedState)(void* ctx, const HmiStatusLedState* state);
    bool (*getStatusLedState)(void* ctx, HmiStatusLedState* out);
    bool (*setStatusLedAutoWifiMode)(void* ctx, bool enabled);
    bool (*isStatusLedAutoWifiMode)(void* ctx);
    bool (*setLedCondition)(void* ctx, HmiLedCondition condition, bool active);
    void (*clearLedConditions)(void* ctx);
    void (*setBootComplete)(void* ctx);
    bool (*setLedEnabled)(void* ctx, bool enabled);
    bool (*setLedBrightness)(void* ctx, uint8_t brightness);
    bool (*getDisplayVersion)(void* ctx, char* out, size_t outLen);
    bool (*getLocalDisplayIdentity)(void* ctx, HmiDisplayIdentity* out);
    bool (*readRtc)(void* ctx, HmiRtcDateTime* out, uint16_t timeoutMs);
    bool (*writeRtc)(void* ctx, const HmiRtcDateTime* value);
    bool (*isDisplaySleeping)(void* ctx);
    void* ctx;
    // Optional: display a temporary black/white UART overlay for this
    // ESP32 firmware OTA (never for a Nextion .tft update).
    bool (*setFirmwareUpdateScreen)(void* ctx, bool active) = nullptr;
    // Optional failure classification, read immediately after failed TFT upload.
    const char* (*getNextionUploadFailure)(void* ctx) = nullptr;
    bool (*uploadNextionFirmware)(void* ctx,
                                  size_t imageSize,
                                  HmiFirmwareReadCallback read,
                                  void* readCtx);
    // IP of the Flow.io peer from the accepted UDP session (never unpaired).
    bool (*getPairedFlowioIp)(void* ctx, char* out, size_t outLen);
    // Browser-requested UART 'rest'; false while a firmware OTA owns the UART.
    bool (*restartNextion)(void* ctx) = nullptr;
};
