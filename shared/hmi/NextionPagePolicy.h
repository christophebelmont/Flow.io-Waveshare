#pragma once

#include "HmiDisplayIdentity.h"
#include <string.h>

namespace NextionPagePolicy {
inline constexpr uint8_t FunctionsPage35V7 = 4U;

inline bool isSmallDisplay(const HmiDisplayIdentity& identity)
{
    return strcmp(identity.compatibility, "NX4832K035_011") == 0;
}

// The 3.5-inch V7 native page order is defined in its canonical HMI
// app.toml. Custom PAGE frames use a separate logical numbering (0,10,11).
// Normalize only native sendme reports, before the common navigation parser.
// Keyboard/globals IDs must not collide with the historic Config/Alarm aliases.
inline uint8_t nativePage35V7(uint8_t physicalPage, const HmiDisplayIdentity& identity,
                              const char* version)
{
    if (!isSmallDisplay(identity) || !version || strcmp(version, "7.0.0") != 0)
        return physicalPage;
    switch (physicalPage) {
        case 0U: return 14U; // globals (not Home)
        case 1U: return 0U;  // pageHome
        case 2U: return 12U; // pageKeyPad
        case 3U: return 13U; // pageKeyBoard
        case 5U: return 10U; // pageCfgMenu
        case 7U: return 11U; // pageAlarms
        default: return physicalPage; // Functions (4), Reboot (6)
    }
}

// Page 4 is Functions on the 3.5-inch V7 HMI, but Reboot on the 800x480 HMI.
inline bool isFunctionsPage(uint8_t pageId, const HmiDisplayIdentity& identity,
                            const char* version)
{
    return pageId == FunctionsPage35V7 && isSmallDisplay(identity) &&
           version && strcmp(version, "7.0.0") == 0;
}

// The 3.5 V7 Home draws its background and static controls with xpic.
// A native wake can restore widgets without replaying those drawing commands.
inline bool needsHomeReloadAfterWake(bool homeVisible, bool overlayActive,
                                    const HmiDisplayIdentity& identity,
                                    const char* version)
{
    return homeVisible && !overlayActive && isSmallDisplay(identity) &&
           version && strcmp(version, "7.0.0") == 0;
}

inline bool showConnectionIndicator(bool linked, const HmiDisplayIdentity& identity)
{
    return linked && !isSmallDisplay(identity);
}
}
