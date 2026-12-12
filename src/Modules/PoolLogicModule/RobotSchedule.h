#pragma once
#include <stdint.h>

// Called only for automatic regulation. Manual commands and temporary
// overrides have their own arbitration and keep the same safety checks.
inline bool robotAutomaticDemand(const bool (&days)[7], bool clockSynced, uint8_t weekday,
                                 bool done, bool filtrationOn, uint32_t filtrationSeconds,
                                 uint8_t delayMinutes, bool running, uint32_t runSeconds,
                                 uint8_t durationMinutes)
{
    if (!filtrationOn || done || !durationMinutes || !clockSynced || weekday >= 7 || !days[weekday]) return false;
    if (running) return runSeconds < uint32_t(durationMinutes) * 60U;
    return filtrationSeconds >= uint32_t(delayMinutes) * 60U;
}
