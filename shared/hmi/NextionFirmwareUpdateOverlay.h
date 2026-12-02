#pragma once
// Shared, allocation-free Nextion screen used while updating an ESP32.
// Direct UART drawing only: NO HMI/TFT recompile or new Nextion page needed.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace NextionFirmwareUpdateOverlay {

struct Size { uint16_t width; uint16_t height; };

inline Size displaySize(const char* compatibility)
{
    // 5-inch/7-inch panels are 800x480; 3.5-inch is 480x320.
    if (compatibility && strncmp(compatibility, "NX8048", 6U) == 0) {
        return {800U, 480U};
    }
    return {480U, 320U};
}

template <typename Send>
bool draw(const char* compatibility, bool remoteDisplay, Send send)
{
    const Size size = displaySize(compatibility);
    // The Home page has autonomous timers (gauges, turbine, alarms) that can
    // repaint over a pixel-only overlay. Page 0 ("globals") exists in every
    // supported HMI 7.0.0, has no animations, and needs no TFT update.
    // Font 1 is a readable text font on both 3.5-inch and 5/7-inch HMIs;
    // font 0 differs by model and is often unsuitable for an OTA message.
    if (!send("page 0")) return false;
    if (!send("cls 0")) return false;
    const char* lines[4] = {
        "MISE A JOUR",
        "EN COURS",
        remoteDisplay ? "REMOTE DISPLAY" : "FLOW.IO",
        "NE PAS ETEINDRE"
    };
    const uint16_t positions[4] = {23U, 35U, 53U, 71U};
    const uint16_t height = (uint16_t)(size.height / 10U);
    for (unsigned i = 0U; i < 4U; ++i) {
        char cmd[112]{};
        const unsigned y = ((unsigned)size.height * positions[i]) / 100U;
        const int n = snprintf(cmd, sizeof(cmd),
                               "xstr 0,%u,%u,%u,1,65535,0,1,1,1,\"%s\"",
                               y, (unsigned)size.width, (unsigned)height, lines[i]);
        if (n <= 0 || (size_t)n >= sizeof(cmd) || !send(cmd)) return false;
    }
    return true;
}

}  // namespace NextionFirmwareUpdateOverlay
