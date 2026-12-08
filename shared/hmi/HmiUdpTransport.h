#pragma once

#include "HmiUdpProtocol.h"
#include "HmiUdpTiming.h"
#include <string.h>

namespace HmiUdpTransport {

// v7 sequence arithmetic: wrap is forward, half the range is ambiguous/old.
inline uint16_t sequenceDistance(uint16_t seq, uint16_t previous) {
    return static_cast<uint16_t>(seq - previous);
}
inline bool sequenceRestarted(uint16_t seq, uint16_t previous) {
    return sequenceDistance(seq, previous) >= 0x8000U;
}
inline bool sequenceReplay(uint16_t seq, uint16_t previous) {
    return seq == previous || sequenceRestarted(seq, previous);
}
inline bool ackRequired(const HmiUdpHeader& header) {
    return (header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U;
}
inline bool isAck(const HmiUdpHeader& header) {
    return header.type == static_cast<uint8_t>(HmiUdpMsgType::Ack) ||
           (header.flags & HMI_UDP_FLAG_IS_ACK) != 0U;
}
inline bool elapsed(uint32_t now, uint32_t since, uint32_t period) {
    return static_cast<uint32_t>(now - since) >= period;
}
inline uint32_t retryDelay(uint8_t attempts) {
    const uint8_t shift = attempts <= 1U ? 0U : attempts >= 5U ? 4U : attempts - 1U;
    const uint32_t delay = HmiUdpTiming::ReliableRetryMs << shift;
    return delay > HmiUdpTiming::ReliableRetryMaxMs ? HmiUdpTiming::ReliableRetryMaxMs : delay;
}

// Storage is supplied by the caller (PSRAM on Flow.io, internal RAM on the
// remote). No allocations and no changes to the on-the-wire frame.
struct ReliableState {
    size_t len = 0U;
    uint16_t seq = 0U;
    HmiUdpMsgType type = HmiUdpMsgType::Error;
    uint8_t attempts = 0U;
    uint32_t lastSendMs = 0U;

    void clear() { *this = {}; }
    void resetSession(bool retainEvent) {
        if (!retainEvent || type != HmiUdpMsgType::HmiEvent) clear();
    }
    bool matchesAck(const HmiUdpHeader& header) const {
        return len != 0U && isAck(header) && header.ack == seq;
    }
    bool prepare(uint8_t* buffer, size_t capacity, HmiUdpMsgType message,
                 uint16_t& nextSeq, uint16_t lastRx, const void* payload, size_t payloadLen) {
        if (len || payloadLen > HMI_UDP_MAX_PACKET - sizeof(HmiUdpHeader) ||
            (payloadLen && !payload)) return false;
        const uint16_t candidate = nextSeq++;
        size_t packetLen = 0;
        if (!hmiUdpBuildPacket(buffer, capacity, packetLen, message, candidate, lastRx,
                               HMI_UDP_FLAG_ACK_REQUIRED, payload, payloadLen)) return false;
        seq = candidate;
        type = message;
        attempts = 0U;
        lastSendMs = 0U;
        len = packetLen;
        return true;
    }
    bool due(uint32_t now) const {
        return len && (!attempts || elapsed(now, lastSendMs, retryDelay(attempts)));
    }
    void sent(uint32_t now) {
        if (attempts < UINT8_MAX) ++attempts;
        lastSendMs = now;
    }
};

struct SendResult {
    bool began = false;
    size_t written = 0U;
    int ended = 0;
    bool ok(size_t expected) const { return began && written == expected && ended == 1; }
};
template<class Udp, class Address>
SendResult send(Udp& udp, const Address& address, uint16_t port, const uint8_t* buffer, size_t len) {
    SendResult result;
    result.began = udp.beginPacket(address, port);
    if (result.began) {
        result.written = udp.write(buffer, len);
        // Arduino UDP must close its packet even on a short write.
        result.ended = udp.endPacket();
    }
    return result;
}
inline bool buildAck(uint8_t* buffer, size_t capacity, size_t& len, uint16_t seq, uint16_t ack) {
    return hmiUdpBuildPacket(buffer, capacity, len, HmiUdpMsgType::Ack, seq, ack,
                             HMI_UDP_FLAG_IS_ACK, nullptr, 0U);
}

// Never parse an extra datagram beyond the budget: NetworkUDP retains it
// internally until read. Oversize/truncated datagrams must be consumed.
template<class Udp, class Valid, class Invalid>
void receive(Udp& udp, uint8_t* buffer, size_t capacity, unsigned budget,
             Valid valid, Invalid invalid) {
    for (unsigned i = 0; i < budget; ++i) {
        const int packetSize = udp.parsePacket();
        if (packetSize <= 0) break;
        if (static_cast<size_t>(packetSize) > capacity) {
            while (udp.available() > 0) (void)udp.read();
            continue;
        }
        const int len = udp.read(buffer, capacity);
        const HmiUdpHeader* header = nullptr;
        const uint8_t* payload = nullptr;
        if (len == packetSize && hmiUdpValidatePacket(buffer, static_cast<size_t>(len), header, payload))
            valid(*header, payload);
        else if (len > 0)
            invalid(buffer, static_cast<size_t>(len));
        while (udp.available() > 0) (void)udp.read();
    }
}

// Role-specific capacity and coalescing policy remain in the endpoints.
template<class T, size_t N> uint8_t nextIndex(uint8_t i, const T (&)[N]) {
    static_assert(N > 1 && N <= 256, "bounded ring");
    return static_cast<uint8_t>((i + 1U) % N);
}
template<class T, size_t N>
bool push(T (&items)[N], uint8_t& head, uint8_t tail, const T& item) {
    const uint8_t next = nextIndex(head, items);
    if (next == tail) return false;
    items[head] = item;
    head = next;
    return true;
}
template<class T, size_t N>
bool peek(const T (&items)[N], uint8_t head, uint8_t tail, T& out) {
    out = T{};
    if (head == tail) return false;
    out = items[tail];
    return true;
}
template<class T, size_t N>
void pop(const T (&items)[N], uint8_t head, uint8_t& tail) {
    if (head != tail) tail = nextIndex(tail, items);
}
template<class T, size_t N>
bool dequeue(const T (&items)[N], uint8_t head, uint8_t& tail, T& out) {
    if (!peek(items, head, tail, out)) return false;
    pop(items, head, tail);
    return true;
}
inline void clearQueue(uint8_t& head, uint8_t& tail) { head = tail = 0U; }

// A live peer owns the data/ACK channel. Discovery/Hello is evaluated by
// the server's existing token policy; a client only accepts Welcome unpaired.
template<class Address>
bool peerAccepted(bool paired, const Address& peer, const Address& source,
                  HmiUdpMsgType type, HmiUdpMsgType discovery) {
    return paired ? source == peer : type == discovery;
}
} // namespace HmiUdpTransport
