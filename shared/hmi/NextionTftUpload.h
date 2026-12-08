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

// Single transfer rate for Flow.io and RemoteDisplay; command baud is independent.
inline constexpr uint32_t UploadBaud = 460800U;
inline constexpr uint32_t InitialAckTimeoutMs = 2000U;
inline constexpr uint32_t RecoveryBaud = 9600U;
enum class StartResult { Ok, CommandFailed, AckTimeout };
template <typename Serial, typename SetBaud, typename Send>
StartResult start(Serial& serial, size_t imageSize, uint32_t commandBaud,
                  SetBaud setBaud, Send send,
                  uint32_t& lastCommandBaud) {
    char command[64];
    const int n = snprintf(command, sizeof(command), "whmi-wri %lu,%lu,0",
                           (unsigned long)imageSize, (unsigned long)UploadBaud);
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
        setBaud(UploadBaud);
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

// Common transaction state. Adapters retain ownership of the UART, data source
// and recovery policy. Every error is reported before another block can start.
enum class Failure { None, NotStarted, Command, InitialAck, Write, PacketAck, FinalAck, Ready };
inline const char* diagnostic(Failure failure) {
    switch (failure) {
        case Failure::None: return nullptr;
        case Failure::NotStarted: return "tft_uart_not_ready";
        case Failure::Command: return "tft_uart_whmi_command_failed";
        case Failure::InitialAck: return "tft_uart_initial_ack_timeout";
        case Failure::Write: return "tft_uart_packet_write_failed";
        case Failure::PacketAck: return "tft_uart_packet_ack_timeout";
        case Failure::FinalAck: return "tft_uart_packet_ack_timeout";
        case Failure::Ready: return "tft_uart_ready_timeout";
    }
    return "tft_uart_unknown";
}
class Session {
public:
    template <typename Serial, typename SetBaud, typename Send>
    bool begin(Serial& serial, size_t size, uint32_t commandBaud,
               SetBaud setBaud, Send send, uint32_t& lastCommandBaud) {
        reset();
        remaining_ = size;
        const auto result = start(serial, size, commandBaud, setBaud, send, lastCommandBaud);
        failure_ = result == StartResult::Ok ? Failure::None :
                   result == StartResult::CommandFailed ? Failure::Command : Failure::InitialAck;
        active_ = failure_ == Failure::None;
        return active_;
    }
    template <typename Serial>
    bool write(Serial& serial, const uint8_t* data, size_t size) {
        if (!active_ || failure_ != Failure::None) return false;
        if (size > remaining_) { failure_ = Failure::Write; return false; }
        const auto result = transfer(serial, data, size, pending_);
        failure_ = result == TransferResult::Ok ? Failure::None :
                   result == TransferResult::WriteFailed ? Failure::Write : Failure::PacketAck;
        if (failure_ == Failure::None) remaining_ -= size;
        return failure_ == Failure::None;
    }
    // Streaming readers must acknowledge a complete intermediate packet
    // before requesting the next chunk. PSRAM readers can defer until write().
    template <typename Serial>
    bool acknowledgeIntermediate(Serial& serial) {
        if (!active_ || failure_ != Failure::None) return false;
        if (!remaining_ || pending_ != PacketSize || !acknowledgePacket(serial)) {
            failure_ = Failure::PacketAck;
            return false;
        }
        pending_ = 0;
        return true;
    }
    template <typename Serial, typename SetBaud>
    bool complete(Serial& serial, uint32_t normalBaud, SetBaud setBaud) {
        if (!active_ || failure_ != Failure::None || remaining_) {
            if (failure_ == Failure::None) failure_ = Failure::Write;
            active_ = false;
            setBaud(normalBaud);
            return false;
        }
        active_ = false;
        const auto result = finish(serial, pending_, normalBaud, setBaud);
        failure_ = result == FinishResult::Ok ? Failure::None :
                   result == FinishResult::AckTimeout ? Failure::FinalAck : Failure::Ready;
        return failure_ == Failure::None;
    }
    Failure failure() const { return failure_; }
    void reset() { pending_ = 0; remaining_ = 0; active_ = false; failure_ = Failure::NotStarted; }
private:
    size_t pending_ = 0;
    size_t remaining_ = 0;
    bool active_ = false;
    Failure failure_ = Failure::NotStarted;
};
}
