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
template<class... Args> void log(const char*, Args...) {}
#define LOGI(...) log(__VA_ARGS__)
#define LOGD(...) log(__VA_ARGS__)
#define LOGW(...) log(__VA_ARGS__)
struct IPAddress {
    IPAddress(int = 0) {}
    unsigned operator[](unsigned) const { return 0; }
};
struct { IPAddress localIP() { return {}; } } WiFi;
constexpr unsigned HMI_UDP_PORT = 42110;
enum class HmiUdpMsgType { Ack };
constexpr uint8_t HMI_UDP_FLAG_IS_ACK = 2;
struct HmiUdpHeader { uint8_t type, flags; uint16_t seq, ack; };
bool hmiUdpValidatePacket(uint8_t* b, size_t, const HmiUdpHeader*& h, const uint8_t*& p) {
    h = reinterpret_cast<HmiUdpHeader*>(b); p = nullptr; return true;
}
struct FakeUdp {
    std::deque<int> queue;
    bool buffered = false;
    int parsePacket() {
        if (buffered || queue.empty()) return 0;
        buffered = true; return sizeof(HmiUdpHeader);
    }
    int read(uint8_t* p, size_t) {
        assert(buffered); p[0] = queue.front(); queue.pop_front();
        buffered = false; return sizeof(HmiUdpHeader);
    }
    int available() { return buffered; }
    int read() { buffered = false; return 0; }
    int remoteIP() { return 1; }
    int remotePort() { return 1; }
};
struct HmiUdpServerModule {
    FakeUdp udp_;
    struct Buffers { uint8_t rx[512]; } storage, *buffers_ = &storage;
    int remoteIp_, remotePort_, handled = 0;
    unsigned reliablePendingSeq_ = 0;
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
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", str(path), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

print("PASS: UDP bursts across receive budgets; transient render/refresh failures; navigation cancellation and retry deadline")
