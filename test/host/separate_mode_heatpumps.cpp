// PHNIX (CN13) and Fairland heat pumps, simulated at wire level.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include <ArduinoJson.h>
#include "Core/Services/PoolDeviceSafety.h"
#include "Modules/IOModule/IOProtocols/Modbus/ModbusRtuCodec.h"
#include "Modules/PoolDeviceModule/Drivers/PoolDeviceDriver.h"
#include "Modules/PoolDeviceModule/Drivers/PoolDriverConfig.h"
#include "Modules/PoolDeviceModule/Drivers/PoolTelemetryJson.h"

uint32_t testNowMs = 0;
using Frame = std::vector<uint8_t>;
enum Mode : uint8_t { Heating, Cooling, Auto }; // Order offered by both profiles.

/** A real slave: decodes the request frame and answers with a frame of its own. */
struct HeatPump {
    bool phnix;
    ModbusMasterService service{};
    ModbusRequest pending{};
    Frame frame;
    bool queued = false, offline = false, rejectMode = false;
    unsigned loseWrites = 0, loseAcks = 0;
    std::map<uint16_t, uint16_t> holding, input;
    bool coil = false;
    uint16_t faults[3]{};
    std::vector<Frame> writes;
    uint16_t nextId = 0;

    explicit HeatPump(bool isPhnix) : phnix(isPhnix) {
        if (phnix) {
            holding = {{1011,0},{1012,1},{1135,250},{1136,270},{1137,260},{2034,0}};
            for (uint16_t r = 2019; r <= 2022; ++r) holding[r] = 0;
            for (uint16_t r = 2045; r <= 2050; ++r) holding[r] = uint16_t(100 + r - 2045);
            for (uint16_t r = 2074; r <= 2077; ++r) holding[r] = 0;
        } else {
            holding = {{0,1},{1,0},{2,112},{3,114},{4,110}}; // 26, 27 and 25 °C.
            for (uint16_t r = 0; r <= 11; ++r) input[r] = 0;
            input[3] = 101; input[4] = 106; input[5] = 60 - 7; // 20.5, 23 and -3.5 °C.
        }
        service.ctx = this;
        service.submit = [](void* ctx, const ModbusRequest* r, uint16_t* id) {
            auto& p = *static_cast<HeatPump*>(ctx);
            uint8_t bytes[32]; size_t length = 0;
            assert(!p.queued && r->slaveAddress == 1 && r->line.baud == 9600);
            assert(ModbusRtuCodec::encodeRequest(*r, bytes, sizeof(bytes), length));
            p.pending = *r; p.frame.assign(bytes, bytes + length); p.queued = true; *id = ++p.nextId;
            return MODBUS_RESULT_OK;
        };
        service.poll = [](void* ctx, uint16_t, ModbusResponse* response) {
            auto& p = *static_cast<HeatPump*>(ctx);
            assert(p.queued); p.queued = false;
            const Frame answer = p.answer();
            if (answer.empty()) { *response = ModbusResponse{}; response->result = MODBUS_RESULT_TIMEOUT; }
            else response->result = ModbusRtuCodec::decodeResponse(p.pending, answer.data(), answer.size(), *response);
            return MODBUS_RESULT_OK;
        };
        service.cancelOwner = [](void* ctx, uint8_t) { static_cast<HeatPump*>(ctx)->queued = false; };
    }
    bool& power() { return coil; }
    bool running() { return phnix ? holding[1011] == 1 : coil; }
    uint16_t mode() { return holding[phnix ? 1012 : 0]; }
    static Frame seal(Frame f) {
        const uint16_t crc = ModbusRtuCodec::crc16(f.data(), f.size());
        f.push_back(uint8_t(crc)); f.push_back(uint8_t(crc >> 8)); return f;
    }
    Frame exception(uint8_t function, uint8_t code) { return seal({1, uint8_t(function | 0x80), code}); }
    Frame answer() {
        if (offline) return {};
        const uint8_t function = frame[1];
        const uint16_t address = uint16_t(frame[2] << 8 | frame[3]), value = uint16_t(frame[4] << 8 | frame[5]);
        if (function == 5 || function == 6) {
            writes.push_back(frame);
            if (loseWrites) { --loseWrites; return {}; }
            if (function == 5) {
                assert(!phnix && address == 0 && (value == 0 || value == 0xFF00));
                coil = value != 0;
            } else {
                // Nothing but power, mode and the three setpoints may ever be written.
                assert(phnix ? address == 1011 || address == 1012 || (address >= 1135 && address <= 1137) : address == 0 || (address >= 2 && address <= 4));
                const bool modeWrite = address == (phnix ? 1012 : 0);
                if (modeWrite && rejectMode) return exception(function, 3);
                holding[address] = value;
            }
            if (loseAcks) { --loseAcks; return {}; }
            return frame;
        }
        Frame out{1, function, 0};
        if (function == 1 || function == 2) {
            assert(!phnix);
            assert(function == 1 ? address == 0 && value == 1 : address == 48 && value == 48);
            out[2] = uint8_t((value + 7) / 8);
            for (uint8_t i = 0; i < out[2]; ++i)
                out.push_back(function == 1 ? uint8_t(coil ? 0xFF : 0xFE) : uint8_t(faults[i / 2] >> (i % 2 ? 8 : 0)));
            return seal(out);
        }
        auto& bank = function == 3 ? holding : input;
        assert(function == 3 || (function == 4 && !phnix));
        out[2] = uint8_t(value * 2);
        for (uint16_t i = 0; i < value; ++i) {
            if (!bank.count(uint16_t(address + i))) return exception(function, 2);
            out.push_back(uint8_t(bank[uint16_t(address + i)] >> 8)); out.push_back(uint8_t(bank[uint16_t(address + i)]));
        }
        return seal(out);
    }
};

struct Scenario {
    HeatPump pac;
    PoolDriverConfig config;
    SerialDeviceDriver driver;
    uint32_t now = 100;
    explicit Scenario(bool phnix) : pac(phnix) {
        testNowMs = now;
        char error[96]{};
        assert(parsePoolDriverConfig(phnix ? R"({"kind":3,"serial":{"model":7}})" : R"({"kind":3,"serial":{"model":8}})",
                                     config, error, sizeof(error)));
        assert(driver.begin(config, nullptr, &pac.service, 1));
    }
    void target(bool running, float celsius, uint8_t mode, uint32_t revision) {
        testNowMs = now; driver.applyTarget({running, celsius, mode}, revision);
    }
    void advance(uint32_t duration) { while (duration--) { testNowMs = now++; driver.tick(testNowMs, true); } }
    const PoolDeviceFeedback& state() { return driver.readState(); }
    uint16_t raw(float celsius) const { return pac.phnix ? uint16_t(lroundf(celsius * 10)) : uint16_t(celsius * 2 + 60); }
    uint16_t modeValue(uint8_t mode) const { return config.serial.modes.options[mode].value; }
    uint16_t setpoint(uint8_t mode) { return pac.holding[uint16_t((pac.phnix ? 1135 : 2) + modeValue(mode))]; }
    bool applied(bool running, float celsius, uint8_t mode) {
        return state().phase == PoolCommandPhase::Applied && state().observedValid && state().observed.running == running &&
            pac.running() == running && (!running || (state().observed.mode == mode && pac.mode() == modeValue(mode) &&
            std::fabs(state().observed.setpoint - celsius) < .01f && setpoint(mode) == raw(celsius)));
    }
};

void commands(bool phnix) {
    Scenario s(phnix);
    // Already in heating: setpoint then power, and no useless mode write once the mode is known.
    s.target(false, 25, Heating, 1); s.advance(8000);
    s.pac.writes.clear();
    s.target(true, 28, Heating, 2); s.advance(6000);
    assert(s.applied(true, 28, Heating) && s.pac.writes.size() == 2);
    if (phnix) {
        assert((s.pac.writes[0] == HeatPump::seal({1,6,0x04,0x70,0x01,0x18})));
        assert((s.pac.writes[1] == HeatPump::seal({1,6,0x03,0xF3,0x00,0x01})));
    } else {
        assert((s.pac.writes[0] == HeatPump::seal({1,6,0,3,0,116})));
        assert((s.pac.writes[1] == HeatPump::seal({1,5,0,0,0xFF,0})));
    }
    const auto heating = s.setpoint(Heating);
    s.target(true, 22, Cooling, 3); s.advance(6000);
    assert(s.applied(true, 22, Cooling) && s.setpoint(Heating) == heating);
    s.target(true, 24, Auto, 4); s.advance(6000);
    assert(s.applied(true, 24, Auto));
    s.pac.writes.clear();
    s.target(false, 24, Heating, 5); s.advance(8000);
    assert(s.applied(false, 24, Heating) && s.pac.mode() == s.modeValue(Auto));
    // The stop is the very first write.
    assert(s.pac.writes[0][1] == (phnix ? 6 : 5) && s.pac.writes[0][4] == 0 && s.pac.writes[0][5] == 0);
    const auto writes = s.pac.writes.size();
    s.advance(120000);
    assert(s.pac.writes.size() == writes && s.state().phase == PoolCommandPhase::Applied);
}

void panelChanges(bool phnix) {
    Scenario s(phnix);
    s.target(true, 28, Heating, 1); s.advance(6000);
    const auto writes = s.pac.writes.size();
    // New mode at the panel: never pair it with the previous mode's setpoint.
    s.pac.holding[phnix ? 1012 : 0] = s.modeValue(Auto);
    bool seen = false;
    for (int i = 0; i < 15000; ++i) {
        s.advance(1);
        if (!s.state().observedValid || s.state().observed.mode != Auto) continue;
        seen = true;
        assert(std::fabs(s.state().observed.setpoint - 26) < .01f);
    }
    assert(seen);
    s.pac.holding[phnix ? 1137 : 2] = s.raw(30); s.advance(15000);
    assert(std::fabs(s.state().observed.setpoint - 30) < .01f);
    if (phnix) s.pac.holding[1011] = 0; else s.pac.coil = false;
    s.advance(15000);
    assert(!s.state().observed.running && s.pac.writes.size() == writes);
}

void failures(bool phnix) {
    for (unsigned lost : {1U, 2U, 3U}) {
        Scenario s(phnix);
        s.pac.loseWrites = lost;
        s.target(true, 29, Cooling, 1); s.advance(14000);
        assert(s.applied(true, 29, Cooling));
        Scenario t(phnix);
        t.pac.loseAcks = lost;
        t.target(true, 29, Cooling, 1); t.advance(14000);
        assert(t.applied(true, 29, Cooling));
    }
    Scenario refused(phnix);
    refused.pac.rejectMode = true;
    refused.target(true, 24, Cooling, 1); refused.advance(20000);
    assert(!refused.pac.running() && refused.state().phase != PoolCommandPhase::Applied);

    Scenario cut(phnix);
    cut.target(true, 28, Heating, 1); cut.advance(6000);
    const auto writes = cut.pac.writes.size();
    cut.pac.offline = true; cut.advance(40000);
    assert(cut.state().communicationLost && !cut.state().observedValid);
    cut.pac.offline = false; cut.advance(20000);
    assert(!cut.state().communicationLost && cut.applied(true, 28, Heating) && cut.pac.writes.size() == writes);
}

void readings(bool phnix) {
    Scenario s(phnix);
    s.target(true, 28, Heating, 1); s.advance(30000);
    const auto profile = s.config.serial.telemetryProfile;
    auto read = [&] {
        StaticJsonDocument<8192> doc;
        writePoolTelemetryJson(doc.to<JsonObject>(), profile, s.state().telemetry, true);
        assert(!doc.overflowed()); return doc;
    };
    auto near = [](JsonVariant value, float expected) { return std::fabs(value.as<float>() - expected) < .01f; };
    auto doc = read();
    auto t = doc["telemetry"];
    for (JsonPair item : t.as<JsonObject>()) {
        assert(!item.value().isNull());
        if (!strncmp(item.key().c_str(), "hp_", 3)) assert(!item.value().as<bool>());
    }
    assert(near(t["water_in"], phnix ? 10.1f : 20.5f) && near(t["water_out"], phnix ? 10.2f : 23));
    assert(near(t["ambient"], phnix ? 10.4f : -3.5f) && near(t["coil"], phnix ? 10.3f : -30));
    if (phnix) assert(t["water_flow"].as<bool>());
    assert(poolLocalFlowPermitsHeat(s.config, s.state(), true, s.now));

    if (phnix) { s.pac.holding[2034] = 4; s.pac.holding[2074] = 0x8200; s.pac.holding[2075] = 8; s.pac.holding[2049] = uint16_t(-35); }
    else { s.pac.faults[0] = 8; s.pac.faults[1] = 2; s.pac.faults[2] = 0x200; }
    s.advance(30000);
    auto after = read();
    assert(after["telemetry"]["hp_water_flow"].as<bool>() && !after["telemetry"]["hp_high_pressure"].as<bool>());
    if (phnix) assert(!after["telemetry"]["water_flow"].as<bool>() && after["telemetry"]["defrost"].as<bool>() && after["telemetry"]["hp_lockout"].as<bool>() && near(after["telemetry"]["ambient"], -3.5f));
    else assert(after["telemetry"]["hp_sensor_water_in"].as<bool>() && after["telemetry"]["hp_fan"].as<bool>());
    assert(!poolLocalFlowPermitsHeat(s.config, s.state(), true, s.now));
    s.pac.offline = true; s.advance(60000);
    assert(read()["telemetry"]["water_in"].isNull() && read()["telemetry"]["hp_water_flow"].isNull());
    if (phnix) s.pac.holding[2034] = 0;
    assert(!poolLocalFlowPermitsHeat(s.config, s.state(), true, s.now));
}

void codec() {
    ModbusRequest r{};
    r.function = MODBUS_FC_WRITE_SINGLE_COIL; r.values[0] = 1;
    assert(!ModbusRtuCodec::validRequest(r));
    r = ModbusRequest{}; r.function = MODBUS_FC_READ_DISCRETE_INPUTS; r.registerCount = 20;
    ModbusResponse out{};
    auto frame = HeatPump::seal({1,2,3,0x34,0x12,0xFF});
    assert(ModbusRtuCodec::decodeResponse(r, frame.data(), frame.size(), out) == MODBUS_RESULT_OK);
    assert(out.registerCount == 2 && out.values[0] == 0x1234 && out.values[1] == 0x000F);
    frame = HeatPump::seal({1,2,2,0x34,0x12});
    assert(ModbusRtuCodec::decodeResponse(r, frame.data(), frame.size(), out) == MODBUS_RESULT_PROTOCOL_ERROR);
}

int main() {
    codec();
    for (bool phnix : {true, false}) { commands(phnix); panelChanges(phnix); failures(phnix); readings(phnix); }
    puts("PHNIX and Fairland heat pumps: commands, modes, panel changes, recovery and readings passed");
}
