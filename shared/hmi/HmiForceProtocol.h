#pragma once
#include <stdint.h>

namespace HmiForceProtocol {
// Roles, not physical slot indexes, are sent by the common 5/7-inch HMI.
// The controller resolves the current configured assignment before any action.
enum Role : uint8_t { Filtration, Ph, Treatment, Robot, Filling, Heater, Count };
inline constexpr uint8_t Summary = 255;
inline constexpr uint8_t Page = 9;
inline constexpr uint32_t Durations[] = {0, 30, 120, 300, 1800}; // 0 = release
// Bit 6 is outside the original six roles. Legacy controllers reject STOP
// requests instead of interpreting them as timed starts.
inline constexpr uint8_t Stop = 0x40;
inline bool decode(uint8_t packed, uint8_t& role, uint32_t& seconds) {
    role = (packed & ~Stop) / 8U;
    const uint8_t action = packed % 8U;
    if (((packed & Stop) && !action) || role >= Count || action >= sizeof(Durations) / sizeof(Durations[0])) return false;
    seconds = Durations[action];
    return true;
}
}
