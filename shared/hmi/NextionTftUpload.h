#pragma once
#include <Arduino.h>

namespace NextionTftUpload {
inline constexpr uint32_t ReadyTimeoutMs = 45000U;
template <typename Serial>
bool waitByte(Serial& serial, uint8_t expected, uint32_t timeoutMs) {
    const uint32_t started = millis();
    while ((uint32_t)(millis() - started) < timeoutMs) {
        while (serial.available() > 0) {
            if (serial.read() == expected) return true;
        }
        delay(1);
    }
    return false;
}
template <typename Serial>
bool waitReady(Serial& serial, uint32_t timeoutMs = ReadyTimeoutMs) {
    const uint32_t started = millis();
    uint8_t matched = 0U;
    while ((uint32_t)(millis() - started) < timeoutMs) {
        while (serial.available() > 0) {
            const int value = serial.read();
            if (matched == 0U) {
                if (value == 0x88) matched = 1U;
            } else if (value == 0xFF) {
                if (++matched == 4U) return true;
            } else {
                matched = value == 0x88 ? 1U : 0U;
            }
        }
        delay(1);
    }
    return false;
}
}
