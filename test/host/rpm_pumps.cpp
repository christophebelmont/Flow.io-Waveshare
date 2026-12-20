// Speck BADU VS and Emaux SPV/EPV profiles against a fake pump which follows the manuals.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <ArduinoJson.h>
#include "Modules/IOModule/IOProtocols/Modbus/ModbusRtuCodec.h"
#include "Modules/PoolDeviceModule/Drivers/PoolDeviceDriver.h"
#include "Modules/PoolDeviceModule/Drivers/PoolDriverConfig.h"
#include "Modules/PoolDeviceModule/Drivers/PoolTelemetryJson.h"

uint32_t testNowMs = 0;
using Frame = std::vector<uint8_t>;

struct Pump {
    bool speck;
    ModbusMasterService service{};
    ModbusRequest pending{};
    bool queued = false, offline = false, running = false, ignoreStart = false;
    unsigned loseAcks = 0;
    uint16_t startStop = 0, target = 0, power = 350, fault = 0, code = 0, primingSpeed = 0;
    uint32_t primingMs = 0, primingUntil = 0;
    int error = -3; // The measured speed is never exactly the requested one.
    std::vector<Frame> writes;
    uint16_t nextId = 0;

    uint16_t speed() const {
        return !running ? 0 : testNowMs < primingUntil ? primingSpeed : uint16_t(target + error);
    }
    uint16_t read(uint8_t function, uint16_t address) const {
        if (speck) {
            assert(function == 3);
            switch (address) {
                case 40003: return speed();
                case 40005: return code;
                case 40015: return power;
            }
        } else {
            assert(function == 4);
            switch (address) {
                case 1: return speed();
                case 2: return power;
                case 3: return running ? 1 : 0;
                case 4: return fault;
                case 5: return code;
            }
        }
        assert(!"undocumented register"); return 0;
    }
    void write(uint16_t address, uint16_t value) {
        if (address == (speck ? 40004 : 9)) {
            assert(value >= (speck ? 600 : 800) && value <= (speck ? 3000 : 3400));
            target = value; return;
        }
        assert(address == (speck ? 40000 : 8));
        assert(value == 1 || value == (speck ? 0 : 2));
        const bool start = value == 1;
        // Speck only reacts to a change of this register.
        if (speck && value == startStop) return;
        startStop = value;
        if (start && ignoreStart) return;
        if (start && !running) primingUntil = testNowMs + primingMs;
        running = start;
    }
    explicit Pump(bool isSpeck) : speck(isSpeck) {
        service.ctx = this;
        service.submit = [](void* ctx, const ModbusRequest* request, uint16_t* id) {
            auto& p = *static_cast<Pump*>(ctx);
            assert(!p.queued && ModbusRtuCodec::validRequest(*request));
            assert(request->slaveAddress == 1 && request->line.baud == (p.speck ? 19200U : 9600U));
            p.pending = *request; p.queued = true; *id = ++p.nextId;
            if (request->function == 6) {
                uint8_t frame[32]; size_t length = 0;
                assert(ModbusRtuCodec::encodeRequest(*request, frame, sizeof(frame), length));
                p.writes.emplace_back(frame, frame + length);
                if (!p.offline) p.write(request->registerAddress, request->values[0]);
            }
            return MODBUS_RESULT_OK;
        };
        service.poll = [](void* ctx, uint16_t, ModbusResponse* response) {
            auto& p = *static_cast<Pump*>(ctx);
            assert(p.queued); p.queued = false;
            *response = ModbusResponse{};
            response->registerCount = p.pending.registerCount;
            const bool write = p.pending.function == 6;
            const bool lost = write && p.loseAcks;
            if (lost) --p.loseAcks;
            response->result = p.offline || lost ? MODBUS_RESULT_TIMEOUT : MODBUS_RESULT_OK;
            if (!write && response->result == MODBUS_RESULT_OK)
                for (uint8_t i = 0; i < p.pending.registerCount; ++i)
                    response->values[i] = p.read(p.pending.function, uint16_t(p.pending.registerAddress + i));
            return MODBUS_RESULT_OK;
        };
        service.cancelOwner = [](void* ctx, uint8_t) { static_cast<Pump*>(ctx)->queued = false; };
    }
};

struct Scenario {
    Pump pump;
    PoolDriverConfig config;
    SerialDeviceDriver driver;
    uint32_t now = 100;
    explicit Scenario(bool speck) : pump(speck) {
        testNowMs = now;
        char error[96]{};
        assert(parsePoolDriverConfig(speck ? R"({"kind":3,"serial":{"model":5}})" : R"({"kind":3,"serial":{"model":6}})",
                                     config, error, sizeof(error)));
        assert(poolPersistsRequestedSpeed(config));
        assert(driver.begin(config, nullptr, &pump.service, 1));
    }
    void target(bool running, float rpm, uint32_t revision) { testNowMs = now; driver.applyTarget({running, rpm}, revision); }
    void advance(uint32_t duration) { while (duration--) { testNowMs = now++; driver.tick(testNowMs, true); } }
    const PoolDeviceFeedback& state() { return driver.readState(); }
    bool applied(bool running) {
        return state().phase == PoolCommandPhase::Applied && state().observedValid &&
            state().observed.running == running && pump.running == running;
    }
};

void commands(bool speck) {
    Scenario s(speck);
    s.target(true, 1500, 1); s.advance(5000);
    assert(s.applied(true) && s.state().observed.setpoint == 1497);
    assert(s.pump.writes.size() == 2);
    if (speck) {
        assert((s.pump.writes[0] == Frame{0x01,0x06,0x9C,0x44,0x05,0xDC,0xE5,0x46}));
        assert((s.pump.writes[1] == Frame{0x01,0x06,0x9C,0x40,0x00,0x01,0x67,0x8E}));
    } else {
        assert((s.pump.writes[0] == Frame{0x01,0x06,0x00,0x09,0x05,0xDC,0x5B,0x01}));
        assert((s.pump.writes[1] == Frame{0x01,0x06,0x00,0x08,0x00,0x01,0xC9,0xC8}));
    }
    s.target(true, 2200, 2); s.advance(5000);
    assert(s.applied(true) && s.state().observed.setpoint == 2197);
    s.target(false, 2200, 3); s.advance(5000);
    assert(s.applied(false));
    s.target(true, 1000, 4); s.advance(60000);
    assert(s.applied(true) && s.state().observed.setpoint == 997);
}

void priming(bool speck) {
    Scenario s(speck);
    s.pump.primingMs = 300000; s.pump.primingSpeed = speck ? 2850 : 2900;
    s.target(true, 1500, 1); s.advance(120000);
    assert(s.applied(true) && s.state().observed.setpoint == s.pump.primingSpeed);
    const auto writes = s.pump.writes.size();
    s.advance(240000);
    assert(s.applied(true) && s.state().observed.setpoint == 1497 && s.pump.writes.size() == writes);
}

void failures(bool speck) {
    Scenario lost(speck);
    lost.pump.loseAcks = 2;
    lost.target(true, 1500, 1); lost.advance(12000);
    assert(lost.applied(true) && lost.pump.target == 1500);

    Scenario refused(speck);
    refused.pump.ignoreStart = true;
    refused.target(true, 1500, 1); refused.advance(20000);
    assert(refused.state().phase == PoolCommandPhase::Expired && !refused.state().observed.running);

    Scenario cut(speck);
    cut.target(true, 1500, 1); cut.advance(5000);
    cut.pump.offline = true; cut.advance(30000);
    assert(cut.state().communicationLost && !cut.state().observedValid);
    cut.pump.offline = false; cut.advance(15000);
    assert(!cut.state().communicationLost && cut.state().observedValid && cut.pump.running);
}

void readings(bool speck) {
    Scenario s(speck);
    s.target(true, 1500, 1); s.advance(10000);
    const auto profile = s.config.serial.telemetryProfile;
    auto read = [&] {
        StaticJsonDocument<2048> doc;
        writePoolTelemetryJson(doc.to<JsonObject>(), profile, s.state().telemetry, true);
        assert(!doc.overflowed()); return doc;
    };
    auto doc = read();
    assert(doc["telemetry"]["power"].as<float>() == 350 && !strcmp(doc["telemetry_units"]["power"], "W"));
    assert(doc["telemetry_error"].as<int>() == 0 && doc["telemetry"]["fault_code"].as<int>() == 0);
    if (!speck) assert(!doc["telemetry"]["pump_fault_active"].as<bool>());
    s.pump.fault = 1; s.pump.code = speck ? 5 : 30; s.advance(10000);
    doc = read();
    assert(doc["telemetry"]["fault_code"].as<int>() == (speck ? 5 : 30));
    if (!speck) assert(doc["telemetry"]["pump_fault_active"].as<bool>());
}

int main() {
    for (bool speck : {true, false}) { commands(speck); priming(speck); failures(speck); readings(speck); }
    puts("Speck BADU VS and Emaux SPV/EPV: commands, priming, recovery and readings passed");
}
