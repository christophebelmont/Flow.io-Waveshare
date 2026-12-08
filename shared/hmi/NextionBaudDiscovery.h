#pragma once
#include <Arduino.h>

namespace NextionBaudDiscovery {
template <typename Probe>
uint32_t find(uint32_t preferred, Probe probe) {
    const uint32_t candidates[] = {preferred, 9600U, 115200U, 19200U,
                                   57600U, 38400U, 4800U, 2400U};
    for (size_t i = 0; i < sizeof(candidates)/sizeof(candidates[0]); ++i) {
        const uint32_t baud = candidates[i];
        if (!baud) continue;
        bool duplicate = false;
        for (size_t j = 0; j < i; ++j)
            if (candidates[j] == baud) duplicate = true;
        if (!duplicate && probe(baud)) return baud;
    }
    return 0U;
}
template <typename Serial, typename SetBaud, typename Send>
bool probe(Serial& serial, uint32_t baud, SetBaud setBaud, Send send) {
    setBaud(baud);
    while (serial.available() > 0) (void)serial.read();
    send("DRAKJHSUYDGBNCJHGJKSHBDN");
    send("");
    serial.flush();
    delay(40U);
    while (serial.available() > 0) (void)serial.read();
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        send("connect");
        serial.flush();
        const uint32_t started = millis();
        const char prefix[] = "comok ";
        size_t matched = 0;
        unsigned ff = 0;
        while ((uint32_t)(millis() - started) < 500U) {
            while (serial.available() > 0) {
                const int b = serial.read();
                if (matched < sizeof(prefix)-1) {
                    matched = b == prefix[matched] ? matched+1 : (b == 'c' ? 1U : 0U);
                } else {
                    ff = b == 0xFF ? ff+1 : 0;
                    if (ff == 3) return true;
                }
            }
            delay(1);
        }
        delay(110U);
    }
    return false;
}

template <typename Serial, typename SetBaud, typename Send>
uint32_t discover(Serial& serial, uint32_t preferred, SetBaud setBaud, Send send) {
    return find(preferred, [&](uint32_t baud) { return probe(serial, baud, setBaud, send); });
}
}
