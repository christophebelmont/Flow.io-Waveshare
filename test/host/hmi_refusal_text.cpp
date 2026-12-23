#include "Core/Services/PoolRefusalJson.h"
#include "Modules/HMIModule/HmiRefusalText.h"
#include <cassert>
#include <cstdio>

int main()
{
    for (uint8_t i = 1; i < uint8_t(PoolRefusal::Count); ++i) {
        PoolRefusalDetail detail;
        detail.reason = PoolRefusal(i);
        assert(poolRefusalFromName(poolRefusalName(detail.reason)) == detail.reason);
        // Longest accented name and extreme temperatures.
        const bool named = (detail.reason >= PoolRefusal::DependencyOff && detail.reason <= PoolRefusal::DependencyBlocked) ||
            detail.reason == PoolRefusal::FiltrationNeeded;
        if (named) strcpy(detail.device, "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9x");
        detail.value = -10.5f; detail.limit = 40.5f;
        char text[64];
        hmiRefusalText(detail, text, sizeof(text));
        assert(text[0] && text[0] != ' ' && strlen(text) <= kHmiRefusalTextMax);
        size_t lead = 0, tail = 0;
        for (const char* c = text; *c; ++c) {
            lead += uint8_t(*c) == 0xC3; tail += (uint8_t(*c) & 0xC0) == 0x80;
            assert(uint8_t(*c) >= 32 && (named || uint8_t(*c) < 0x80));
        }
        assert(lead == tail);
        printf("%s|%s\n", poolRefusalName(detail.reason), text);
    }
    assert(poolRefusalFromName("unknown") == PoolRefusal::None && poolRefusalFromName(nullptr) == PoolRefusal::None);
}
