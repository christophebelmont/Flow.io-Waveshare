#pragma once
/**
 * @file NextionTftRecovery.h
 * @brief Recovery policy for physically unidentified Nextion displays.
 *
 * Only a deliberate, model-specific request may recover a display without a
 * valid UART "connect" response (e.g. DATA ERROR or first provisioning).
 * A real UART-verified model always wins: recovery cannot override a mismatch.
 * This is admission policy only; HTTP SHA-256 preverification remains mandatory.
 */
#include "NextionDisplayIdentity.h"
#include <string.h>

namespace NextionTftRecovery {

inline bool supportedModel(const char* compatibility)
{
    return compatibility &&
           (strcmp(compatibility, "NX4832K035_011") == 0 ||
            strcmp(compatibility, "NX8048P050_011") == 0 ||
            strcmp(compatibility, "NX8048P070_011") == 0);
}

inline bool allowed(const HmiDisplayIdentity* uartIdentity,
                    const char* requestedCompatibility,
                    bool explicitlyConfirmedRecovery)
{
    if (!supportedModel(requestedCompatibility)) return false;
    if (uartIdentity) {
        return isNextionDisplayCompatible(*uartIdentity, requestedCompatibility);
    }
    return explicitlyConfirmedRecovery;
}

} // namespace NextionTftRecovery
