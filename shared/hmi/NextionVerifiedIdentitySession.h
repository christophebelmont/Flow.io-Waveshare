#pragma once
/**
 * @file NextionVerifiedIdentitySession.h
 * @brief Identity confirmed on physical UART during THIS ESP32 boot only.
 *
 * The hardware model cannot change while the RemoteDisplay stays powered.
 * Updating the TFT resets the Nextion driver's runtime/version state, not the
 * physical model. A subsequent same-model update must remain possible.
 *
 * Intentionally RAM-only: the NVS model cache is a UI hint, never permission
 * to flash a TFT after a new ESP32 boot. The caller synchronizes cross-core
 * reads and writes.
 */
#include "HmiDisplayIdentity.h"

class NextionVerifiedIdentitySession {
public:
    bool rememberPhysical(const HmiDisplayIdentity& observed)
    {
        if (observed.model[0] == '\0' || observed.compatibility[0] == '\0') return false;
        identity_ = observed;
        known_ = true;
        return true;
    }

    bool read(HmiDisplayIdentity& out) const
    {
        if (!known_) return false;
        out = identity_;
        return true;
    }

private:
    HmiDisplayIdentity identity_{};
    bool known_ = false;
};
