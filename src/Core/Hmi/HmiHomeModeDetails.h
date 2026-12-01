#pragma once

#include "Core/Services/IPoolConfiguration.h"

// Optional configuration metadata in globals.vaStates / HomeStateBits.
// Bits 0..15 retain their legacy meanings; bits 16..18 remain Wi-Fi RSSI.
// The 035 ignores these fields. The 050/070 decides the labels and applies
// the Off/Winter display rules locally, using the existing mode bits.
constexpr uint8_t kHmiHomeDisinfectionShift = 19U;
constexpr uint8_t kHmiHomePhCorrectionShift = 21U;

constexpr uint32_t hmiHomeDisinfectionBits(PoolDisinfectionMethod method)
{
    switch (method) {
        case PoolDisinfectionMethod::ChlorineBromine: return 1UL << kHmiHomeDisinfectionShift;
        case PoolDisinfectionMethod::SaltElectrolysis: return 2UL << kHmiHomeDisinfectionShift;
        case PoolDisinfectionMethod::ActiveOxygen: return 3UL << kHmiHomeDisinfectionShift;
        case PoolDisinfectionMethod::Disabled: return 0U;
    }
    return 0U;
}

constexpr uint32_t hmiHomePhCorrectionBits(PoolPhCorrection correction)
{
    switch (correction) {
        case PoolPhCorrection::Minus: return 1UL << kHmiHomePhCorrectionShift;
        case PoolPhCorrection::Plus: return 2UL << kHmiHomePhCorrectionShift;
        case PoolPhCorrection::Disabled: return 0U;
    }
    return 0U;
}
