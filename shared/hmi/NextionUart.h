#pragma once
#include <Arduino.h>
namespace NextionUart {
template <typename Serial>
bool send(Serial& serial, const char* command) {
    if (!command) return false;
    serial.print(command);
    for (unsigned i = 0; i < 3; ++i) serial.write(uint8_t(0xFF));
    return true;
}
template <typename Reload>
void onWake(bool& sleeping, bool reloadHome, Reload reload) {
    sleeping = false;
    if (reloadHome) reload();
}
template <typename Send>
bool requestWake(Send send) { return send("sleep=0"); }
}
