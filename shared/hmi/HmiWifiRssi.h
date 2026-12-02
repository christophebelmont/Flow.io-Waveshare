#pragma once
/**
 * @file HmiWifiRssi.h
 * @brief Shared 0..4 RSSI encoding for Flow.io and RemoteDisplay Nextion HMI.
 *
 * Only HomeStateBits bits 16..18 represent Wi-Fi signal strength.
 * The remainder of the bitmap keeps its existing meanings.
 */
#include <stdint.h>

namespace HmiWifiRssi {
inline constexpr uint8_t LevelShift = 16U;
inline constexpr uint32_t LevelMask = (uint32_t)0x7U << LevelShift;

// Preserve existing 7.0.0 Nextion thresholds and 0=offline semantics.
inline uint8_t levelFromRssi(int32_t rssi)
{
    if (rssi <= -127) return 0U;
    if (rssi <= -85) return 1U;
    if (rssi <= -76) return 2U;
    if (rssi <= -68) return 3U;
    return 4U;
}

inline uint32_t withLevel(uint32_t stateBits, uint8_t level)
{
    return (stateBits & ~LevelMask)
         | ((uint32_t)(level & 0x7U) << LevelShift);
}

inline uint32_t withRssi(uint32_t stateBits, bool connected, int32_t rssi)
{
    return withLevel(stateBits, connected ? levelFromRssi(rssi) : 0U);
}
} // namespace HmiWifiRssi
