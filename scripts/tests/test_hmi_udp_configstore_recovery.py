#!/usr/bin/env python3
"""Exercise the production receive and render loops without an ESP32/Nextion."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
server = next((ROOT / "src").rglob("HmiUdpServerModule.cpp")).read_text()
client = next((ROOT / "NextionRemoteDisplay/src").rglob("FlowConnectDisplayUdpClientModule.cpp")).read_text()


def method(source, name):
    start = source.index("void " + name + "(")
    cursor = source.index("{", start)
    depth = 1
    end = cursor + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


# Fake NetworkUDP with the real Arduino parsePacket contract: a buffered
# datagram prevents another parse until read() has consumed it.
source = r'''
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <deque>
#include "shared/hmi/HmiUdpTransport.h"
template<class... Args> void log(const char*, Args...) {}
#define LOGI(...) log(__VA_ARGS__)
#define LOGD(...) log(__VA_ARGS__)
#define LOGW(...) log(__VA_ARGS__)
struct IPAddress {
    unsigned value = 0;
    IPAddress(unsigned v = 0) : value(v) {}
    unsigned operator[](unsigned) const { return value; }
    bool operator==(const IPAddress& other) const { return value == other.value; }
};
struct { IPAddress localIP() { return {}; } } WiFi;
struct FakeUdp {
    std::deque<int> queue;
    bool buffered = false;
    unsigned source = 1;
    HmiUdpMsgType type = HmiUdpMsgType::Hello;
    bool invalidCrc = false;
    int parsePacket() {
        if (buffered || queue.empty()) return 0;
        buffered = true; return sizeof(HmiUdpHeader) + sizeof(HmiUdpHelloPayload);
    }
    int read(uint8_t* p, size_t) {
        assert(buffered);
        size_t len = 0;
        HmiUdpHelloPayload hello{};
        assert(hmiUdpBuildPacket(p, HMI_UDP_MAX_PACKET, len, type,
                                 queue.front(), 0, 0, &hello, sizeof(hello)));
        if (invalidCrc) p[len-1] ^= 1;
        queue.pop_front(); buffered = false; return static_cast<int>(len);
    }
    int available() { return buffered; }
    int read() { buffered = false; return 0; }
    IPAddress remoteIP() { return IPAddress(source); }
    int remotePort() { return 1; }
};
struct HmiUdpServerModule {
    FakeUdp udp_;
    struct Buffers { uint8_t rx[512]; } storage, *buffers_ = &storage;
    IPAddress remoteIp_, authenticatedRemoteIp_{1};
    int remotePort_, handled = 0;
    bool displayOnline_ = true;
    HmiUdpTransport::ReliableState reliable_{};
    bool isValidInboundMessage_(const HmiUdpHeader& h) const {
        return hmiUdpValidInbound(h, HmiUdpReceiver::Server);
    }
    void handlePacket_(const HmiUdpHeader&, const uint8_t*, uint32_t) { ++handled; }
    void readUdp_(uint32_t);
};
struct FakeNextion {
    bool sleeping = false, config = true, ready = false;
    unsigned renders = 0, refreshes = 0;
    bool isSleeping() { return sleeping; }
    bool isConfigPage() { return config; }
    template<class T> bool renderConfigMenu(T&) { ++renders; return ready; }
    template<class T> bool refreshConfigMenuValues(T&) { ++refreshes; return ready; }
    bool setObjectVisible(const char*, bool) { return true; }
};
struct FlowConnectDisplayUdpClientModule {
    FakeNextion nextion_;
    struct View { unsigned pageIndex = 0, rowCountOnPage = 6; } configView_;
    bool linked_ = true, configPageActive_ = true, configBatchActive_ = false;
    bool configRenderPending_ = true, configValuesPending_ = true, inputLocked_ = true;
    uint32_t configRenderDueMs_ = 120, configValuesDueMs_ = 80, configValuesStartedMs_ = 0, inputLockedAtMs_ = 0;
    static constexpr uint32_t ConfigRenderRetryMs = 120, InputLockMaxMs = 5000;
    void setInputLocked_(bool locked, const char*, uint32_t) { inputLocked_ = locked; }
    void logDisplayState_(const char*) {}
    void cancelConfigRendering_(uint32_t, const char*);
    void serviceConfigRendering_(uint32_t);
};
'''
source += method(server, "HmiUdpServerModule::readUdp_") + "\n"
source += method(client, "FlowConnectDisplayUdpClientModule::cancelConfigRendering_") + "\n"
source += method(client, "FlowConnectDisplayUdpClientModule::serviceConfigRendering_") + "\n"
source += r'''
int main() {
    HmiUdpServerModule s;
    s.udp_.queue = {1,2,3,4,5,6,7,8,9};
    s.readUdp_(0); assert(s.handled == 4 && !s.udp_.buffered);
    s.readUdp_(1); assert(s.handled == 8 && !s.udp_.buffered);
    s.readUdp_(2); assert(s.handled == 9 && s.udp_.queue.empty());
    // A valid CRC from a foreign host cannot replace the paired address.
    s.udp_.source = 2; s.udp_.queue = {10};
    s.readUdp_(3); assert(s.handled == 9 && s.remoteIp_.value == 1);
    // Malformed or wrong-direction payloads never reach the session handler.
    s.udp_.source = 1; s.udp_.invalidCrc = true; s.udp_.queue = {11};
    s.readUdp_(4); assert(s.handled == 9);
    s.udp_.invalidCrc = false; s.udp_.type = HmiUdpMsgType::Welcome; s.udp_.queue = {12};
    s.readUdp_(5); assert(s.handled == 9);
    s.displayOnline_ = false; s.udp_.source = 2; s.udp_.type = HmiUdpMsgType::Hello; s.udp_.queue = {13};
    s.readUdp_(6); assert(s.handled == 10 && s.remoteIp_.value == 2);
    FlowConnectDisplayUdpClientModule c;
    c.serviceConfigRendering_(120); // temporarily not ready
    assert(c.configRenderPending_ && c.inputLocked_ && c.nextion_.renders == 1);
    c.serviceConfigRendering_(239); assert(c.nextion_.renders == 1);
    c.nextion_.ready = true;
    c.serviceConfigRendering_(240);
    assert(!c.configRenderPending_ && !c.configValuesPending_ && !c.inputLocked_);
    assert(c.nextion_.renders == 2 && c.nextion_.refreshes == 0);
    c.configValuesPending_ = true; c.configValuesDueMs_ = 300;
    c.nextion_.ready = false; c.serviceConfigRendering_(300);
    assert(c.configValuesPending_ && c.nextion_.refreshes == 1);
    c.nextion_.ready = true; c.serviceConfigRendering_(420);
    assert(!c.configValuesPending_ && c.nextion_.refreshes == 2);
    c.configRenderPending_ = c.configValuesPending_ = c.inputLocked_ = true;
    c.nextion_.config = false; c.serviceConfigRendering_(500);
    assert(c.nextion_.renders == 2 && c.configRenderPending_);
    c.cancelConfigRendering_(501, "home");
    assert(!c.inputLocked_ && !c.configRenderPending_ && !c.configValuesPending_);
    c.configValuesPending_ = true; c.configValuesDueMs_ = 501;
    c.serviceConfigRendering_(5000); assert(!c.configValuesPending_);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "test.cpp"
    path.write_text(source)
    binary = Path(tmp) / "test"
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-I" + str(ROOT), "-I" + str(ROOT/"src"), str(path), str(ROOT/"src/Core/Hmi/HmiUdpProtocol.cpp"), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

print("PASS: UDP bursts across receive budgets; transient render/refresh failures; navigation cancellation and retry deadline")
