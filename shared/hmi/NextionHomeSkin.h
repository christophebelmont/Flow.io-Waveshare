#pragma once
#include "HmiCalibrationProtocol.h"
/** Shared Nextion Origin/Anim policy: no ESP32, UART or UDP dependencies.
 * Flow.io owns the skin selection; the remote only consumes HomeStateBits.
 * Only combined 800x480 TFTs expose the marker; old TFTs stay Origin.
 */
#include "HmiEventTypes.h"
#include <stdint.h>
#include <string.h>

namespace NextionHomeSkin {
inline constexpr const char* DualHomeProbe = "globals.vaDualHome.val";
inline constexpr const char* NativeHomeSkin = "globals.vaHomeSkin";
inline constexpr const char* NativeHomeSkinProbe = "globals.vaHomeSkin.val";
inline constexpr const char* OriginPageCommand = "page pageHome";
inline constexpr const char* AnimPageCommand = "page pageHomeAnim";
// Physical page IDs in the combined 800x480 HMI app.toml.
inline constexpr uint8_t NativeOriginPage = 1U;
inline constexpr uint8_t NativeAnimPage = 10U;

inline bool supportsDualHome(const char* version, bool markerRead, uint32_t marker) {
    return version != nullptr && version[0] != '\0' &&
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

// sendme / 0x66 uses PHYSICAL page numbers, whereas the custom PAGE
// event uses LOGICAL Home=0, Config=10. Combined HMI physical page 10
// is pageHomeAnim, not Config. Normalize ONLY native reports: custom
// menu PAGE=10 must continue to mean Config.
inline uint8_t logicalPageFromNativeReport(
    uint8_t nativePageId, bool dualHomeAvailable, uint8_t logicalHomePageId) {
    // Last native page of the dual-Home HMI; 11 is the logical Alarm code.
    if (dualHomeAvailable && nativePageId == HmiCalibrationProtocol::NativePage)
        return HmiCalibrationProtocol::Page;
    return (dualHomeAvailable &&
            (nativePageId == NativeOriginPage || nativePageId == NativeAnimPage)) ?
           logicalHomePageId : nativePageId;
}
// Shared state machine for both UART drivers. Only I/O callbacks and the
// transport-specific boot/recovery lifecycle stay in the target adapters.
class Navigation {
public:
    void reset(bool preservePreference = false) {
        dualHomeAvailable_ = false;
        nativeHomeNavigation_ = false;
        activeAnim_ = false;
        homeLoadPending_ = false;
        if (!preservePreference) preferredAnim_ = false;
    }

    template <typename ReadNumber>
    void probe(bool versionDetected, const char* version, ReadNumber read) {
        uint32_t marker = 0U;
        const bool markerRead = versionDetected && version != nullptr &&
            version[0] != '\0' && read(DualHomeProbe, marker, 140U);
        dualHomeAvailable_ = supportsDualHome(version, markerRead, marker);
        uint32_t nativeSkin = 0U;
        nativeHomeNavigation_ = dualHomeAvailable_ &&
            read(NativeHomeSkinProbe, nativeSkin, 140U);
    }

    template <typename ReadNumber>
    void onVersionDetected(bool changed, const char* version, ReadNumber read) {
        if (changed || !dualHomeAvailable_) probe(true, version, read);
    }

    bool dualHomeAvailable() const { return dualHomeAvailable_; }
    bool selectedAnim() const { return selectAnim(dualHomeAvailable_, preferredAnim_); }
    void setPreferred(bool anim) { preferredAnim_ = anim; }
    void cacheStateBits(uint32_t bits) { setPreferred(wantsAnim(bits)); }
    void reportActive(bool anim) {
        activeAnim_ = anim;
        homeLoadPending_ = false;
    }

    // Both skins send the same logical PAGE=Home. Anim alone announces
    // its capability before HomeSync. Do not treat the shared PAGE frame
    // itself as Origin, and wait until the load sequence has completed.
    void beginHomeLoad() { homeLoadPending_ = dualHomeAvailable_; }
    void confirmHomeLoad() {
        if (homeLoadPending_) reportActive(false);
    }

    // An unsolicited reset or a missed custom load frame must not leave
    // the cached skin stale. Native sendme distinguishes the physical pages.
    bool reportNativePage(uint8_t nativePage) {
        if (!dualHomeAvailable_) return false;
        if (nativePage == NativeOriginPage || nativePage == NativeAnimPage) {
            reportActive(nativePage == NativeAnimPage);
            return true;
        }
        return false;
    }
    const char* homeCommand() const { return pageCommand(dualHomeAvailable_, preferredAnim_); }
    bool needsSwitch() const {
        return !homeLoadPending_ &&
            NextionHomeSkin::needsSwitch(dualHomeAvailable_, preferredAnim_, activeAnim_);
    }

    template <typename WriteNumber>
    bool sync(WriteNumber write) const {
        return !nativeHomeNavigation_ || write(NativeHomeSkin, preferredAnim_ ? 1U : 0U);
    }

    template <typename WriteNumber, typename SendCommand>
    bool requestHome(WriteNumber write, SendCommand send) {
        if (!sync(write) || !send(homeCommand())) return false;
        reportActive(selectedAnim());
        return true;
    }

    // Older dual-home HMIs always navigate to Origin. New native HMIs
    // select the correct page themselves, so do not issue a second command.
    bool legacyReturnNeedsRedirect(bool enteredHome, bool emitEvents) {
        if (nativeHomeNavigation_ || !enteredHome) return false;
        reportActive(false);
        return emitEvents && needsSwitch();
    }

    uint8_t logicalPage(uint8_t nativePage, uint8_t logicalHome) const {
        return logicalPageFromNativeReport(nativePage, dualHomeAvailable_, logicalHome);
    }

private:
    bool dualHomeAvailable_ = false;
    bool nativeHomeNavigation_ = false;
    bool preferredAnim_ = false;
    bool activeAnim_ = false;
    bool homeLoadPending_ = false;
};

}  // namespace NextionHomeSkin
