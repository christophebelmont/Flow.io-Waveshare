// Host-side tests for the shared Nextion ESP32 OTA overlay command stream.
#include <cassert>
#include <string>
#include <vector>
#include "../../shared/hmi/NextionFirmwareUpdateOverlay.h"

using NextionFirmwareUpdateOverlay::draw;

static void check(const char* model, bool remote, int width, int height)
{
    std::vector<std::string> calls;
    const bool ok = draw(model, remote, [&](const char* command) {
        calls.emplace_back(command);
        return true;
    });
    assert(ok && calls.size() == 6);
    assert(calls[0] == "page 0");
    assert(calls[1] == "cls 0");
    assert(calls[2].find("xstr 0,") == 0);
    assert(calls[2].find("," + std::to_string(width) + ",") != std::string::npos);
    assert(calls[2].find(",1,65535,0,1,1,1,") != std::string::npos);
    assert(calls[2].find("MISE A JOUR") != std::string::npos);
    assert(calls[3].find("EN COURS") != std::string::npos);
    assert(calls[4].find(remote ? "REMOTE DISPLAY" : "FLOW.IO") != std::string::npos);
    assert(calls[5].find("NE PAS ETEINDRE") != std::string::npos);
    const auto y = std::to_string(height * 23 / 100);
    assert(calls[2].find("xstr 0," + y + ",") == 0);
    for (const auto& c : calls) assert(c.size() < 112);
}

int main()
{
    check("NX4832K035_011", false, 480, 320);
    check("NX4832K035_011", true, 480, 320);
    check("NX8048P050_011", false, 800, 480);
    check("NX8048P050_011", true, 800, 480);
    check("NX8048P070_011", false, 800, 480);
    check("NX8048P070_011", true, 800, 480);

    // Transport failures must propagate; the ESP32 update itself is not
    // blocked by an inability to draw this optional status screen.
    unsigned attempts = 0;
    const bool ok = draw("NX4832K035_011", true, [&](const char*) {
        return ++attempts < 3;
    });
    assert(!ok && attempts == 3);
}
