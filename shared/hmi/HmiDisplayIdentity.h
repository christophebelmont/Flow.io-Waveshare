#pragma once
#include <stddef.h>
#include <stdint.h>
// Same hardware identity and canonical model for ESP32 and ESP32-S3.
static constexpr size_t HMI_DISPLAY_VERSION_TEXT_MAX = 9U; // "99.99.99" + NUL.
static constexpr size_t HMI_DISPLAY_MODEL_TEXT_MAX = 40U;

enum class HmiDisplayTouchType : uint8_t {
    Unknown = 0,
    None,
    Resistive,
    Capacitive
};

struct HmiDisplayIdentity {
    char model[HMI_DISPLAY_MODEL_TEXT_MAX]{};
    char compatibility[HMI_DISPLAY_MODEL_TEXT_MAX]{};
    char applicationVersion[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    uint16_t deviceFirmwareVersion = 0U;
    HmiDisplayTouchType touchType = HmiDisplayTouchType::Unknown;
};

