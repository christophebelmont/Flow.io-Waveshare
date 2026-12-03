#pragma once
/** Shared Nextion Origin/Anim policy: no ESP32, UART or UDP dependencies.
 * Flow.io owns the skin selection; the remote only consumes HomeStateBits.
 * Only combined 800x480 TFTs expose the marker; old TFTs stay Origin.
 */
#include "HmiEventTypes.h"
#include <stdint.h>
#include <string.h>

namespace NextionHomeSkin {
inline constexpr const char* DualHomeProbe = "globals.vaDualHome.val";
inline constexpr const char* OriginPageCommand = "page pageHome";
inline constexpr const char* AnimPageCommand = "page pageHomeAnim";

inline bool supportsDualHome(const char* version, bool markerRead, uint32_t marker) {
    return version != nullptr && strcmp(version, "7.0.0") == 0 &&
           markerRead && marker == 1U;
}
inline bool wantsAnim(uint32_t stateBits) {
    return (stateBits & (1UL << HMI_HOME_STATE_ANIM_SKIN)) != 0U;
}
inline bool selectAnim(bool dualHomeAvailable, bool preferredAnim) {
    return dualHomeAvailable && preferredAnim;
}
inline const char* pageCommand(bool dualHomeAvailable, bool preferredAnim) {
    return selectAnim(dualHomeAvailable, preferredAnim) ?
           AnimPageCommand : OriginPageCommand;
}
inline bool needsSwitch(bool dualHomeAvailable, bool preferredAnim, bool activeAnim) {
    return dualHomeAvailable && selectAnim(dualHomeAvailable, preferredAnim) != activeAnim;
}
}  // namespace NextionHomeSkin
