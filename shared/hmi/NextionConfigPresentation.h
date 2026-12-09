#pragma once

#include <stdint.h>
#include <string.h>

// Capabilities are advertised by the native HMI, not inferred from a version
// number shared by multiple 7.0.0 releases. Older screens use the same
// pagination and font behavior as before without addressing missing objects.
namespace NextionConfigPresentation {
inline constexpr const char* FeatureProbe = "globals.vaHmiFeatures.val";
inline constexpr uint32_t NativePagination = 1U;
inline constexpr uint32_t Utf8Fonts = 2U;

class Features {
public:
    void reset() { flags_ = 0U; }
    template <typename ReadNumber>
    void probe(const char* version, const char* model, ReadNumber read) {
        reset();
        if (!version || !version[0] || !model ||
            (strncmp(model, "NX8048P050", 10U) != 0 &&
             strncmp(model, "NX8048P070", 10U) != 0)) return;
        uint32_t flags = 0U;
        if (read(FeatureProbe, flags, 140U)) flags_ = flags;
    }
    bool nativePagination() const { return (flags_ & NativePagination) != 0U; }
    bool utf8Fonts() const { return (flags_ & Utf8Fonts) != 0U; }
private:
    uint32_t flags_ = 0U;
};

// Captioned 3.5-inch controls remain visible but disabled when unavailable.
// Other layouts hide unavailable controls. The alarm page has neither object.
// The view owns permissions; a refresh must also revoke stale touch permissions.
template <typename Show, typename Touch>
bool updateNavigation(bool canBack, bool canValidate, bool alwaysVisible, bool alarm,
                      Show show, Touch touch) {
    if (alarm) return true;
    bool ok = true;
    const auto button = [&](uint8_t slot, const char* name, bool allowed) {
        if (!allowed) ok = touch(name, false) && ok;
        ok = show(slot, name, alwaysVisible || allowed) && ok;
        if (allowed) ok = touch(name, true) && ok;
    };
    button(1U, "bBack", canBack);
    button(2U, "bValid", canValidate);
    return ok;
}

// Both transports use identical page bounds and touch permissions. Native
// pagination changes only the presentation; the controller remains authoritative.
template <typename SendNumber, typename Show, typename Touch, typename Redraw>
void update(uint8_t pageIndex, uint8_t pageCount, bool native, bool browsing,
            SendNumber number, Show show, Touch touch, Redraw redraw) {
    const unsigned pages = pageCount ? pageCount : 1U;
    const unsigned page = pageIndex < pages ? (unsigned)pageIndex + 1U : pages;
    const bool canPrev = browsing && pageCount > 1U && page > 1U;
    const bool canNext = browsing && pageCount > 1U && page < pages;
    number("nPage", page);
    number("nPages", pages);
    if (native) {
        redraw();
    }
    // Native redraw may show the buttons again. Revoke visibility afterwards
    // in EDIT and single-page menus, regardless of the installed HMI layout.
    if (!native || !browsing || pages == 1U) {
        show("bPrev", canPrev);
        show("bNext", canNext);
    }
    touch("bPrev", canPrev);
    touch("bNext", canNext);
}
} // namespace NextionConfigPresentation
