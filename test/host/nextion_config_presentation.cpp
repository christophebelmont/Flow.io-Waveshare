#include "shared/hmi/NextionConfigPresentation.h"
#include "shared/hmi/NextionTextEncoding.h"
#include "shared/hmi/HmiViews/ConfigMenuView.h"
#include <cassert>
#include <cstring>
#include <string>
#include <vector>

using namespace NextionConfigPresentation;

// Run exactly the same native and fallback policy with each view capacity.
template <size_t N> void exercisePagination() {
    ConfigMenuViewTemplate<N> view{};
    std::vector<std::string> cmds;
    auto record = [&](const char* object, const char* op, unsigned value) {
        cmds.push_back(std::string(object) + op + std::to_string(value));
    };
    auto num = [&](const char* o, unsigned n) { record(o, "=", n); };
    auto show = [&](const char* o, bool b) { record(o, " vis=", b); };
    auto touch = [&](const char* o, bool b) { record(o, " tsw=", b); };
    auto redraw = [&]() { cmds.emplace_back("redraw"); };
    for (unsigned pages : {0U, 1U, 2U, 9U, 255U}) {
        for (unsigned index : {0U, 1U, 4U, 254U, 255U}) {
            view.pageCount = pages; view.pageIndex = index;
            unsigned total = pages ? pages : 1U;
            unsigned page = index < total ? index + 1U : total;
            unsigned prev = pages > 1 && page > 1;
            unsigned next = pages > 1 && page < total;
            for (bool native : {false, true}) for (bool browsing : {false, true}) {
                cmds.clear();
                update(view.pageIndex, view.pageCount, native, browsing, num, show, touch, redraw);
                assert(cmds[0] == "nPage=" + std::to_string(page));
                assert(cmds[1] == "nPages=" + std::to_string(total));
                size_t position = 2;
                if (native) assert(cmds[position++] == "redraw");
                if (!native || !browsing || total == 1U) {
                    assert(cmds[position++] == "bPrev vis=" + std::to_string(browsing && prev));
                    assert(cmds[position++] == "bNext vis=" + std::to_string(browsing && next));
                }
                assert(cmds[position++] == "bPrev tsw=" + std::to_string(browsing && prev));
                assert(cmds[position++] == "bNext tsw=" + std::to_string(browsing && next));
                assert(position == cmds.size());
            }
        }
    }
}
int main() {
    Features f;
    unsigned calls = 0;
    auto read = [&](const char* expr, uint32_t& value, uint16_t timeout) {
        assert(std::strcmp(expr, FeatureProbe) == 0 && timeout == 140U);
        ++calls; value = NativePagination | Utf8Fonts; return true;
    };
    f.probe("7.0.0", "NX4832K035_011", read);
    assert(!calls && !f.nativePagination() && !f.utf8Fonts());
    f.probe("6.0.0", "NX8048P050_011", [](const char*, uint32_t&, uint16_t) {return false;});
    assert(!f.nativePagination() && !f.utf8Fonts());
    for (const char* model : {"NX8048P050_011", "NX8048P070_011"}) {
        f.probe("7.0.0", model, read);
        assert(f.nativePagination() && f.utf8Fonts());
        f.probe("7.0.0", model, [](const char*, uint32_t&, uint16_t) {return false;});
        assert(!f.nativePagination() && !f.utf8Fonts());
    }
    assert(calls == 2);
    exercisePagination<64>(); exercisePagination<28>();
    using namespace NextionTextEncoding;
    char out[96];
    for (const char* month : {"Février", "Août", "Décembre"}) {
        sanitize(out, sizeof out, month); assert(std::strcmp(out, month) == 0);
    }
    sanitize(out, sizeof out, "Février", true); assert(std::strcmp(out, "F\xE9" "vrier") == 0);
    sanitize(out, sizeof out, "Ao\xFB" "t"); assert(std::strcmp(out, "Août") == 0);
    sanitize(out, sizeof out, "Décembre", true); assert(std::strcmp(out, "D\xE9" "cembre") == 0);
    sanitize(out, sizeof out, "Réglages \\\"°C"); assert(std::strcmp(out, "Réglages \\\\\\\"°C") == 0);
    sanitize(out, 2, "éa"); assert(!out[0]);
    sanitize(out, 3, "éa"); assert(std::strcmp(out, "é") == 0);
    sanitize(out, 4, "😀"); assert(!out[0]);
    assert(legacyLatinMonth(HmiHomeTextField::MonthText, true, false));
    assert(!legacyLatinMonth(HmiHomeTextField::MonthText, true, true));
    assert(!legacyLatinMonth(HmiHomeTextField::MonthText, false, false));
    assert(!legacyLatinMonth(HmiHomeTextField::WaterTemp, true, false));
}
