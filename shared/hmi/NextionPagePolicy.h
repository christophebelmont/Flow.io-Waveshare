#pragma once

#include "HmiDisplayIdentity.h"
#include <string.h>

namespace NextionPagePolicy {
inline constexpr uint8_t FunctionsPage35V7 = 4U;

inline bool isSmallDisplay(const HmiDisplayIdentity& identity)
{
    return strcmp(identity.compatibility, "NX4832K035_011") == 0;
}

// Page 4 is Functions on the 3.5-inch V7 HMI, but Reboot on the 800x480 HMI.
inline bool isFunctionsPage(uint8_t pageId, const HmiDisplayIdentity& identity,
                            const char* version)
{
    return pageId == FunctionsPage35V7 && isSmallDisplay(identity) &&
           version && strcmp(version, "7.0.0") == 0;
}

inline bool showConnectionIndicator(bool linked, const HmiDisplayIdentity& identity)
{
    return linked && !isSmallDisplay(identity);
}
}
