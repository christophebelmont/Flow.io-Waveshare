#pragma once
#include "NextionTftUpload.h"
#include "NextionBaudDiscovery.h"
#include "NextionUart.h"

// Owns the suspended local HMI UART only during a TFT update.
class NextionLocalUpload {
public:
    NextionLocalUpload(uint32_t baud, int rx, int tx)
        : uploadBaud_(baud), rx_(rx), tx_(tx) {}
    String statusMessage;
    bool prepareUpload(uint32_t size) {
        auto set = [this](uint32_t baud) { Serial2.begin(baud, SERIAL_8N1, rx_, tx_); };
        auto send = [](const char* cmd) { return NextionUart::send(Serial2, cmd); };
        normalBaud_ = NextionBaudDiscovery::find(115200U, [&](uint32_t baud) {
            return NextionBaudDiscovery::probe(Serial2, baud, set, send);
        });
        if (!normalBaud_) return fail("nextion baud discovery failed");
        delay(100);
        send("runmod=2");
        delay(60);
        if (!echo("mystop_yesABC")) return fail("nextion echo test failed");
        uint32_t sleep = 0, dim = 0;
        if (!number("get sleep", sleep) || !number("get dim", dim) || !echo("ABC"))
            return fail("nextion sleep/dim preflight failed");
        if (sleep) { send("sleep=0"); delay(1000); }
        if (!dim) { send("dim=100"); delay(15); }
        uint32_t commandBaud = 0;
        auto result = NextionTftUpload::start(Serial2, size, normalBaud_, uploadBaud_,
            [](uint32_t baud) { Serial2.updateBaudRate(baud); }, send, commandBaud);
        return result == NextionTftUpload::StartResult::Ok || fail("nextion initial ACK failed");
    }
    bool upload(const uint8_t* data, size_t count) {
        auto result = NextionTftUpload::transfer(Serial2, data, count, pending_);
        return result == NextionTftUpload::TransferResult::Ok ||
            fail(result == NextionTftUpload::TransferResult::AckTimeout ?
                 "nextion block ACK timeout" : "nextion UART write failed");
    }
    bool finishUpload() {
        const auto result = NextionTftUpload::finish(Serial2, pending_, normalBaud_,
            [](uint32_t baud) { Serial2.updateBaudRate(baud); });
        return result == NextionTftUpload::FinishResult::Ok ||
            fail(result == NextionTftUpload::FinishResult::AckTimeout ?
                 "nextion final block ACK timeout" : "nextion ready timeout");
    }
    void end(bool) { Serial2.end(); pending_ = 0; }
private:
    uint32_t uploadBaud_, normalBaud_ = 0;
    int rx_, tx_;
    size_t pending_ = 0;
    bool fail(const char* reason) { statusMessage = reason; return false; }
    void drain() { while (Serial2.available() > 0) (void)Serial2.read(); }
    bool echo(const char* value) {
        drain();
        char cmd[48];
        snprintf(cmd, sizeof(cmd), "print \"%s\"", value);
        NextionUart::send(Serial2, cmd);
        Serial2.flush();
        size_t matched = 0;
        const uint32_t start = millis();
        while ((uint32_t)(millis()-start) < 500U) {
            while (Serial2.available() > 0) {
                int b = Serial2.read();
                matched = b == value[matched] ? matched+1 : (b == value[0] ? 1U : 0U);
                if (!value[matched]) return true;
            }
            delay(1);
        }
        return false;
    }
    bool number(const char* cmd, uint32_t& value) {
        drain();
        NextionUart::send(Serial2, cmd);
        Serial2.flush();
        if (!NextionTftUpload::waitByte(Serial2, 0x71, 500U)) return false;
        uint8_t bytes[7];
        size_t n = 0;
        const uint32_t start = millis();
        while (n < sizeof(bytes) && (uint32_t)(millis()-start) < 500U) {
            if (Serial2.available() > 0) bytes[n++] = uint8_t(Serial2.read());
            else delay(1);
        }
        if (n != sizeof(bytes) || bytes[4]!=255 || bytes[5]!=255 || bytes[6]!=255) return false;
        value = uint32_t(bytes[0]) | (uint32_t(bytes[1])<<8) |
                (uint32_t(bytes[2])<<16) | (uint32_t(bytes[3])<<24);
        return true;
    }
};
