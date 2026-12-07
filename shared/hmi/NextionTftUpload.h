#pragma once
#include <Arduino.h>

namespace NextionTftUpload {
inline constexpr uint32_t ReadyTimeoutMs = 45000U;
template <typename Serial>
bool waitByte(Serial& serial, uint8_t expected, uint32_t timeoutMs) {
    const uint32_t started = millis();
    while ((uint32_t)(millis() - started) < timeoutMs) {
        while (serial.available() > 0) {
            if (serial.read() == expected) return true;
        }
        delay(1);
    }
    return false;
}
template <typename Serial>
bool waitReady(Serial& serial, uint32_t timeoutMs = ReadyTimeoutMs) {
    const uint32_t started = millis();
    uint8_t matched = 0U;
    while ((uint32_t)(millis() - started) < timeoutMs) {
        while (serial.available() > 0) {
            const int value = serial.read();
            if (matched == 0U) {
                if (value == 0x88) matched = 1U;
            } else if (value == 0xFF) {
                if (++matched == 4U) return true;
            } else {
                matched = value == 0x88 ? 1U : 0U;
            }
        }
        delay(1);
    }
    return false;
}

// A partial input chunk is allowed, but an ACK is required at every
// 4096-byte boundary and after the final partial block.
inline constexpr size_t PacketSize = 4096U;
inline constexpr uint32_t PacketAckTimeoutMs = 5000U;
template <typename Serial>
bool writeChunk(Serial& serial, const uint8_t* data, size_t size) {
    return serial.write(data, size) == size;
}
template <typename Serial>
bool acknowledgePacket(Serial& serial) {
    serial.flush();
    return waitByte(serial, 0x05, PacketAckTimeoutMs);
}

enum class TransferResult { Ok, WriteFailed, AckTimeout };
template <typename Serial, typename Counter>
TransferResult transfer(Serial& serial, const uint8_t* data, size_t size, Counter& pending) {
    if ((!data && size) || pending > PacketSize) return TransferResult::WriteFailed;
    while (size) {
        if (pending == PacketSize) {
            if (!acknowledgePacket(serial)) return TransferResult::AckTimeout;
            pending = 0;
        }
        const size_t room = PacketSize - pending;
        const size_t count = size < room ? size : room;
        if (!writeChunk(serial, data, count)) return TransferResult::WriteFailed;
        pending += count;
        data += count;
        size -= count;
        delay(1);
    }
    return TransferResult::Ok;
}

inline constexpr uint32_t UploadBaud = 460800U;
inline constexpr uint32_t InitialAckTimeoutMs = 2000U;
inline constexpr uint32_t RecoveryBaud = 9600U;
enum class StartResult { Ok, CommandFailed, AckTimeout };
template <typename Serial, typename SetBaud, typename Send>
StartResult start(Serial& serial, size_t imageSize, uint32_t commandBaud,
                  uint32_t uploadBaud, SetBaud setBaud, Send send,
                  uint32_t& lastCommandBaud) {
    char command[64];
    const int n = snprintf(command, sizeof(command), "whmi-wri %lu,%lu,0",
                           (unsigned long)imageSize, (unsigned long)uploadBaud);
    if (!imageSize || n <= 0 || (size_t)n >= sizeof(command)) return StartResult::CommandFailed;
    const uint32_t bauds[] = {commandBaud, RecoveryBaud};
    for (size_t attempt = 0; attempt < 2; ++attempt) {
        if (attempt && bauds[attempt] == commandBaud) continue;
        setBaud(bauds[attempt]);
        while (serial.available() > 0) (void)serial.read();
        lastCommandBaud = bauds[attempt];
        if (attempt) {
            (void)send("DRAKJHSUYDGBNCJHGJKSHBDN");
            (void)send("");
            serial.flush();
            delay(40U);
            while (serial.available() > 0) (void)serial.read();
        }
        if (!send(command)) {
            setBaud(commandBaud);
            return StartResult::CommandFailed;
        }
        serial.flush();
        setBaud(uploadBaud);
        if (waitByte(serial, 0x05, InitialAckTimeoutMs)) return StartResult::Ok;
        setBaud(commandBaud);
    }
    return StartResult::AckTimeout;
}

// Final block ACK confirms reception only. Restore command baud and wait
// for the panel's ready frame without transmitting any UART commands.
enum class FinishResult { Ok, AckTimeout, ReadyTimeout };
template <typename Serial, typename SetBaud>
FinishResult finish(Serial& serial, size_t pending, uint32_t normalBaud, SetBaud setBaud) {
    if (!pending || !acknowledgePacket(serial)) {
        setBaud(normalBaud);
        return FinishResult::AckTimeout;
    }
    setBaud(normalBaud);
    return waitReady(serial) ? FinishResult::Ok : FinishResult::ReadyTimeout;
}
}
