#pragma once
// Shared STA retry decisions for Waveshare ESP32-S3 and RemoteDisplay ESP32.
// Timing uses unsigned millisecond deltas across millis() wraparound.
#include <stdint.h>

namespace FlowWifiRetry {

constexpr uint32_t BeginSuccessBackoffMs = 1500U;
constexpr uint32_t BeginFailureBackoffMs = 8000U;

// A zero stamp means WiFi.begin() has not been called yet.
inline bool beginAllowed(uint32_t nowMs, uint32_t lastBeginMs, uint32_t backoffMs)
{
    return lastBeginMs == 0U || (uint32_t)(nowMs - lastBeginMs) >= backoffMs;
}

// Preserve the existing strict ">" timeout semantics.
inline bool elapsedMoreThan(uint32_t nowMs, uint32_t sinceMs, uint32_t durationMs)
{
    return (uint32_t)(nowMs - sinceMs) > durationMs;
}

// Valid for deadlines not more than 2^31 ms into the future.
// Unlike now < deadline, this works when millis() rolls past UINT32_MAX.
inline bool beforeDeadline(uint32_t nowMs, uint32_t deadlineMs)
{
    return deadlineMs != 0U && (int32_t)(nowMs - deadlineMs) < 0;
}

} // namespace FlowWifiRetry
