// InverPro IP30S profiles against a fake pump which answers at wire level.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <ArduinoJson.h>
#include "Modules/IOModule/IOProtocols/Modbus/ModbusRtuCodec.h"
#include "Modules/PoolDeviceModule/Drivers/PoolDeviceDriver.h"
#include "Modules/PoolDeviceModule/Drivers/PoolDriverConfig.h"
#include "Modules/PoolDeviceModule/Drivers/PoolSerialProfiles.h"
#include "Modules/PoolDeviceModule/Drivers/PoolTelemetryJson.h"

uint32_t testNowMs = 0;
using Frame = std::vector<uint8_t>;

struct Pump {
    ModbusMasterService service{};
    ModbusRequest pending{};
    bool queued = false, offline = false, loseNextAck = false, ignoreStart = false, v15 = true;
    uint16_t faults = 0, capacity = 0, measured = 0, power = 0;
    uint16_t energy = 1234, mode = 15, version = 102;
    uint16_t voltage = 227, current = 16, temperature = 24;
    uint32_t lastReadAt = 0, longestReadGap = 0;
    std::vector<Frame> writes;
    std::vector<uint16_t> telemetryReads;
    uint16_t nextId = 0;

    Pump() {
        service.ctx = this;
        service.submit = [](void* ctx, const ModbusRequest* request, uint16_t* id) {
            auto& p = *static_cast<Pump*>(ctx);
            assert(!p.queued && ModbusRtuCodec::validRequest(*request));
            assert(request->slaveAddress == 0xAA && request->line.baud == 9600);
            p.pending = *request; p.queued = true; *id = ++p.nextId;
            uint8_t frame[32]; size_t length = 0;
            assert(ModbusRtuCodec::encodeRequest(*request, frame, sizeof(frame), length));
            if (request->function == 0x10) {
                assert(request->registerAddress == 3001 && request->registerCount == 1);
                p.writes.emplace_back(frame, frame + length);
                if (!p.offline) {
                    p.capacity = request->values[0];
                    p.measured = p.ignoreStart ? 0 : p.capacity;
                }
            } else {
                assert(request->function == 3);
                if (request->registerAddress == 2001) {
                    if (p.lastReadAt && testNowMs - p.lastReadAt > p.longestReadGap)
                        p.longestReadGap = testNowMs - p.lastReadAt;
                    p.lastReadAt = testNowMs;
                } else p.telemetryReads.push_back(request->registerAddress);
            }
            return MODBUS_RESULT_OK;
        };
        service.poll = [](void* ctx, uint16_t, ModbusResponse* response) {
            auto& p = *static_cast<Pump*>(ctx);
            assert(p.queued); p.queued = false;
            *response = ModbusResponse{};
            response->registerCount = p.pending.registerCount;
            const bool lost = p.loseNextAck && p.pending.function == 0x10;
            if (lost) p.loseNextAck = false;
            response->result = p.offline || lost ? MODBUS_RESULT_TIMEOUT : MODBUS_RESULT_OK;
            if (response->result != MODBUS_RESULT_OK || p.pending.function == 0x10) return MODBUS_RESULT_OK;
            if (p.pending.registerAddress == 2001) {
                assert(p.pending.registerCount == 4);
                const uint16_t values[] = {p.faults, uint16_t(p.measured ? 1 : 0), p.measured, p.power};
                std::memcpy(response->values, values, sizeof(values));
            } else {
                // The pump rejects reads of more than 8 registers (exception 0x0B).
                assert(p.pending.registerCount <= 8);
                if (!p.v15) { response->result = MODBUS_RESULT_EXCEPTION; response->exceptionCode = 2; return MODBUS_RESULT_OK; }
                if (p.pending.registerAddress == 2007) {
                    assert(p.pending.registerCount == 3);
                    const uint16_t values[] = {p.energy, p.mode, p.version};
                    std::memcpy(response->values, values, sizeof(values));
                } else if (p.pending.registerAddress == 2018) {
                    assert(p.pending.registerCount == 3);
                    const uint16_t values[] = {p.voltage, p.current, p.temperature};
                    std::memcpy(response->values, values, sizeof(values));
                } else {
                    assert(p.pending.registerAddress == 3001 && p.pending.registerCount == 1);
                    response->values[0] = p.capacity;
                }
            }
            return MODBUS_RESULT_OK;
        };
        service.cancelOwner = [](void* ctx, uint8_t) { static_cast<Pump*>(ctx)->queued = false; };
    }
};

struct Scenario {
    Pump pump;
    SerialDeviceDriver driver;
    uint32_t now = 100;
    explicit Scenario(PoolSerialModel model) {
        testNowMs = now;
        PoolDriverConfig config;
        assert(applyPoolSerialProfile(model, config) && validatePoolDriverConfig(config));
        assert(driver.begin(config, nullptr, &pump.service, 1));
    }
    void target(bool running, float percent, uint32_t revision) {
        testNowMs = now; driver.applyTarget({running, percent}, revision);
    }
    void advance(uint32_t duration) {
        for (uint32_t i = 0; i < duration; ++i) { testNowMs = now++; driver.tick(testNowMs, true); }
    }
    const PoolDeviceFeedback& state() { return driver.readState(); }
};

void wireFrames(PoolSerialModel model) {
    Scenario s(model);
    s.target(true, 40, 1); s.advance(3000);
    // Frames captured on the user's IP30S.
    assert(s.pump.writes.size() == 1);
    assert((s.pump.writes[0] == Frame{0xAA,0x10,0x0B,0xB9,0x00,0x01,0x02,0x00,0x28,0x8D,0x10}));
    assert(s.state().phase == PoolCommandPhase::Applied && s.state().observed.running && s.state().observed.setpoint == 40);
    s.target(false, 40, 2); s.advance(3000);
    assert(s.pump.writes.size() == 2);
    assert((s.pump.writes[1] == Frame{0xAA,0x10,0x0B,0xB9,0x00,0x01,0x02,0x00,0x00,0x8D,0x0E}));
    assert(s.state().phase == PoolCommandPhase::Applied && !s.state().observed.running);
}

void priming(PoolSerialModel model) {
    Scenario s(model);
    s.target(true, 50, 1); s.advance(2000);
    s.pump.measured = 105; s.advance(25 * 60 * 1000);
    assert(s.state().phase == PoolCommandPhase::Applied && s.state().observed.setpoint == 105);
    assert(s.pump.writes.size() == 1);
    s.pump.measured = 50; s.advance(3000);
    assert(s.state().phase == PoolCommandPhase::Applied && s.state().observed.setpoint == 50);
    // Polling never stops long enough for the pump to return to local control.
    assert(s.pump.longestReadGap <= 2100);
}

void acknowledgedWithoutStart() {
    Scenario s(PoolSerialModel::InverProV1);
    s.pump.ignoreStart = true;
    s.target(true, 60, 1); s.advance(5000);
    assert(s.state().phase == PoolCommandPhase::Confirming && !s.state().observed.running);
    s.advance(15000);
    assert(s.state().phase == PoolCommandPhase::Expired);
}

void lostAcknowledgement() {
    Scenario s(PoolSerialModel::InverProV1);
    s.pump.loseNextAck = true;
    s.target(true, 60, 1); s.advance(6000);
    assert(s.state().phase == PoolCommandPhase::Applied && s.pump.writes.size() == 1);
    s.pump.loseNextAck = true; s.pump.offline = true;
    s.target(true, 80, 2); s.advance(1500);
    s.pump.offline = false; s.pump.loseNextAck = false; s.advance(8000);
    assert(s.state().phase == PoolCommandPhase::Applied && s.pump.capacity == 80);
}

void communicationLoss() {
    Scenario s(PoolSerialModel::InverProV15);
    s.target(true, 60, 1); s.advance(4000);
    const auto writes = s.pump.writes.size();
    s.pump.offline = true; s.advance(20000);
    assert(s.state().communicationLost && !s.state().observedValid);
    s.pump.offline = false; s.advance(12000);
    assert(!s.state().communicationLost && s.state().observedValid && s.pump.writes.size() == writes);
}

StaticJsonDocument<8192> json(const PoolDeviceFeedback& state, PoolTelemetryProfile profile) {
    StaticJsonDocument<8192> doc;
    writePoolTelemetryJson(doc.to<JsonObject>(), profile, state.telemetry, true);
    assert(!doc.overflowed());
    return doc;
}

void readingsAndFaults() {
    Scenario v1(PoolSerialModel::InverProV1);
    v1.pump.power = 412; v1.pump.faults = 0x0100;
    v1.target(true, 60, 1); v1.advance(6000);
    auto a = json(v1.state(), PoolTelemetryProfile::InverProV1);
    assert(v1.state().deviceFaults == 0x0100 && v1.pump.telemetryReads.empty());
    assert(a["telemetry"]["power"].as<float>() == 412 && !strcmp(a["telemetry_units"]["power"], "W"));
    assert(a["telemetry"]["pump_fault_no_water"].as<bool>() && !a["telemetry"]["pump_fault_dc_voltage"].as<bool>());
    assert(!a["telemetry"].containsKey("energy") && !a["telemetry"].containsKey("alarm_501"));

    Scenario v15(PoolSerialModel::InverProV15);
    v15.pump.power = 412; v15.pump.faults = 0x0100;
    v15.target(true, 60, 1); v15.advance(6000);
    auto b = json(v15.state(), PoolTelemetryProfile::InverProV15);
    assert(!v15.pump.telemetryReads.empty());
    assert(!b["telemetry"]["pump_fault_no_water"].as<bool>() && b["telemetry"]["pump_fault_dc_voltage"].as<bool>());
    assert(b["telemetry"]["energy"].as<float>() > 1.2339f && b["telemetry"]["energy"].as<float>() < 1.2341f);
    assert(b["telemetry"]["mode_code"].as<int>() == 15 && b["telemetry"]["software_version"].as<int>() == 102);
    v15.pump.faults = 0x0004; v15.advance(3000);
    auto d = json(v15.state(), PoolTelemetryProfile::InverProV15);
    assert(d["telemetry"]["pump_fault_no_water"].as<bool>());
    assert(d["telemetry"]["mains_voltage"].as<float>() == 227 && !strcmp(d["telemetry_units"]["mains_voltage"], "V"));
    assert(d["telemetry"]["current"].as<double>() == 1.6 && d["telemetry"]["internal_temperature"].as<float>() == 24);
    assert(d["telemetry"]["applied_setpoint"].as<float>() == 60);
    v15.pump.offline = true; v15.advance(15000);
    auto stale = json(v15.state(), PoolTelemetryProfile::InverProV15);
    assert(stale["telemetry"]["power"].isNull() && stale["telemetry"]["energy"].isNull());
    assert(stale["telemetry"]["mains_voltage"].isNull() && stale["telemetry"]["applied_setpoint"].isNull());

    // V1.5 selected for a pump without registers 2007-2009: control is unaffected.
    Scenario wrong(PoolSerialModel::InverProV15);
    wrong.pump.v15 = false;
    wrong.target(true, 45, 1); wrong.advance(30000);
    assert(wrong.state().phase == PoolCommandPhase::Applied && !wrong.state().communicationLost);
    auto c = json(wrong.state(), PoolTelemetryProfile::InverProV15);
    assert(c["telemetry"]["energy"].isNull() && !c["telemetry"]["power"].isNull() && c["telemetry_error"].as<int>() != 0);
    assert(c["telemetry"]["mains_voltage"].isNull() && c["telemetry"]["applied_setpoint"].isNull());
}

void configuration() {
    for (uint8_t model : {3, 4}) {
        char text[64], encoded[POOL_DRIVER_CONFIG_BYTES], error[96]{};
        std::snprintf(text, sizeof(text), "{\"kind\":3,\"serial\":{\"model\":%u}}", model);
        PoolDriverConfig config;
        assert(parsePoolDriverConfig(text, config, error, sizeof(error)));
        assert(serializePoolDriverConfig(config, encoded, sizeof(encoded)));
        PoolDriverConfig restored;
        assert(parsePoolDriverConfig(encoded, restored, error, sizeof(error)) && uint8_t(restored.serial.model) == model);
        assert(poolPersistsRequestedSpeed(config));
        assert(poolSerialRawSetpoint(config, 30) == 30 && poolSerialRawSetpoint(config, 47) == 45);
        assert(poolSerialRawSetpoint(config, 48) == 50 && poolSerialRawSetpoint(config, 100) == 100);
        assert(!validatePoolTarget(config, {true, 29}) && !validatePoolTarget(config, {true, 105}));
    }
    PoolDriverConfig config;
    assert(!parsePoolDriverConfig(R"({"kind":3,"serial":{"model":9}})", config, nullptr, 0));
    assert(parsePoolDriverConfig(R"({"kind":3,"serial":{"model":2}})", config, nullptr, 0) && !poolPersistsRequestedSpeed(config));
}

int main() {
    configuration();
    for (auto model : {PoolSerialModel::InverProV1, PoolSerialModel::InverProV15}) { wireFrames(model); priming(model); }
    acknowledgedWithoutStart(); lostAcknowledgement(); communicationLoss(); readingsAndFaults();
    puts("InverPro IP30S V1 and V1.5: wire frames, priming, faults, telemetry and recovery passed");
}
