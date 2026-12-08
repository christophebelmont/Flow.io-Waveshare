#pragma once
/**
 * @file HmiUdpTiming.h
 * @brief Shared Flow.io / RemoteDisplay discovery and heartbeat timings.
 *
 * The remote ESP32 remains awake when its Nextion screen is sleeping.
 * Keep these timers identical on both firmwares; they do not change the
 * UDP wire format or the reliable-message ACK/retry policy.
 */
#include <stdint.h>

namespace HmiUdpTiming {
inline constexpr uint32_t HelloPeriodMs = 500U;
inline constexpr uint32_t PingPeriodMs = 1000U;
inline constexpr uint32_t LinkTimeoutMs = 4000U;
inline constexpr uint32_t ReliableRetryMs = 150U;
inline constexpr uint32_t ReliableRetryMaxMs = 2000U;
} // namespace HmiUdpTiming
