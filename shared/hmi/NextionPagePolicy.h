#pragma once

#include "HmiCalibrationProtocol.h"
#include "HmiDisplayIdentity.h"
#include <string.h>

namespace NextionPagePolicy {
inline constexpr uint8_t NativeHomePage35V7 = 1U;
inline constexpr uint8_t FunctionsPage35V7 = 4U;

// The only deployed legacy layout is the original TFT release.
inline constexpr const char* LegacyLayoutVersion = "6.0.0";
inline bool hasModernLayout(const char* version)
{
    return version && version[0] && strcmp(version, LegacyLayoutVersion) != 0;
}

inline bool isSmallDisplay(const HmiDisplayIdentity& identity)
{
    return strcmp(identity.compatibility, "NX4832K035_011") == 0;
}

inline bool fullRowMenu(const HmiDisplayIdentity& identity, const char* version)
{
    return hasModernLayout(version) && isSmallDisplay(identity);
}

inline bool wideConfigRows(const HmiDisplayIdentity& identity, const char* version)
{
    return hasModernLayout(version) &&
           (strncmp(identity.compatibility, "NX8048P050", 10U) == 0 ||
            strncmp(identity.compatibility, "NX8048P070", 10U) == 0);
}

// The 3.5-inch V7 native page order is defined in its canonical HMI
// app.toml. Custom PAGE frames use a separate logical numbering (0,10,11).
// Normalize only native sendme reports, before the common navigation parser.
// Keyboard/globals IDs must not collide with the historic Config/Alarm aliases.
inline uint8_t nativePage35V7(uint8_t physicalPage, const HmiDisplayIdentity& identity,
                              const char* version)
{
    if (!isSmallDisplay(identity) || !hasModernLayout(version))
        return physicalPage;
    switch (physicalPage) {
        case 0U: return 14U; // globals (not Home)
        case NativeHomePage35V7: return 0U;  // pageHome
        case 2U: return 12U; // pageKeyPad
        case 3U: return 13U; // pageKeyBoard
        case 5U: return 10U; // pageCfgMenu
        case 7U: return 11U; // pageAlarms
        case HmiCalibrationProtocol::NativePage35: return HmiCalibrationProtocol::Page;
        default: return physicalPage; // Functions (4), Reboot (6)
    }
}

// Page 4 is Functions on the 3.5-inch V7 HMI, but Reboot on the 800x480 HMI.
inline bool isFunctionsPage(uint8_t pageId, const HmiDisplayIdentity& identity,
                            const char* version)
{
    return pageId == FunctionsPage35V7 && isSmallDisplay(identity) &&
           hasModernLayout(version);
}

// On the modern 3.5 HMI, pageHome.load sets wup=1 and its unload
// restores wup=255. Timeout configuration must preserve this policy;
// a deliberate PIR return to Home can select it immediately before waking.
inline bool hasNativeWakePagePolicy(const HmiDisplayIdentity& identity,
                                    const char* version)
{
    return isSmallDisplay(identity) && hasModernLayout(version);
}

// The 3.5 V7 Home draws its background and static controls with xpic.
// A native wake can restore widgets without replaying those drawing commands.
inline bool needsHomeReloadAfterWake(bool homeVisible, bool overlayActive,
                                    const HmiDisplayIdentity& identity,
                                    const char* version)
{
    return homeVisible && !overlayActive && hasNativeWakePagePolicy(identity, version);
}

inline bool showConnectionIndicator(bool linked, const HmiDisplayIdentity& identity)
{
    return linked && !isSmallDisplay(identity);
}
}
