#include <stdint.h>
uint32_t testNowMs = 0;
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "Modules/PoolDeviceModule/Drivers/PoolDriverConfig.h"
#include "Modules/PoolDeviceModule/Drivers/PoolSerialHa.h"
#include "Modules/PoolDeviceModule/Drivers/PoolTelemetryJson.h"
#include "Modules/PoolDeviceModule/Drivers/PoolDeviceDriver.h"
#include "Core/Services/PoolDeviceSafety.h"
static void testMqttControl() {
    PoolDriverConfig c; char error[100];
    assert(parsePoolDriverConfig(R"({"kind":0,"outputs":[0],"dependencies":[[23,0,true]]})", c, error, sizeof(error)));
    assert(c.dependencyConfirmed == (1U << 23));
    assert(!parsePoolDriverConfig(R"({"kind":4,"mqtt":{"command_topic":"cmd/#","state_topic":"state"}})",c,error,sizeof(error)));
    assert(!parsePoolDriverConfig(R"({"kind":4,"mqtt":{"command_topic":"cmd","state_topic":"cmd"}})",c,error,sizeof(error)));
    assert(!parsePoolDriverConfig(R"({"kind":4,"mqtt":{"command_topic":"cmd","state_topic":"state","timeout_s":0}})",c,error,sizeof(error)));
    assert(parsePoolDriverConfig(R"({"kind":4,"mirror":true,"mqtt":{"command_topic":"pump/set","state_topic":"pump/status","on":"{\"run\":true}","off":"{\"run\":false}","state_key":"run","state_on":"true","state_off":"false","timeout_s":10}})",c,error,sizeof(error)));
    char encoded[POOL_DRIVER_CONFIG_BYTES];
    assert(serializePoolDriverConfig(c,encoded,sizeof(encoded)));
    assert(parsePoolDriverConfig(encoded,c,error,sizeof(error)) && c.mirror && c.mqtt.timeoutSec==10);
    bool running=false;
    assert(parsePoolMqttState(c.mqtt,R"({"run":true})",running) && running);
    assert(parsePoolMqttState(c.mqtt,R"({"run":false})",running) && !running);
    assert(!parsePoolMqttState(c.mqtt,R"({"other":true})",running));
    assert(!parsePoolMqttState(c.mqtt,"not JSON",running));
    PoolMqttConfig raw;
    assert(parsePoolMqttState(raw,"ON",running) && running);
    assert(parsePoolMqttState(raw,"OFF",running) && !running);
    assert(!parsePoolMqttState(raw,"ONx",running));
    bool connected=true;
    MqttService broker{};
    broker.ctx=&connected;
    broker.isConnected=[](void* ctx) { return *static_cast<bool*>(ctx); };
    broker.enqueue=[](void*,uint8_t producer,uint16_t id,uint8_t,uint8_t) {
        assert(producer==MqttDeviceDriver::ProducerId && id==24);
        return true;
    };
    MqttDeviceDriver device;
    device.attach(&broker);
    assert(device.begin(c,nullptr,nullptr,24));
    auto mirrored=[&] { return poolEquipmentMirrorOn(PoolControlKind::Mqtt,device.readState(),false,true); };
    char topic[80],payload[128];
    MqttBuildContext out{topic,sizeof(topic),payload,sizeof(payload)};
    device.applyTarget({true,100},1);
    device.tick(100,true);
    assert(device.build(out,101)==MqttBuildResult::Ready && !out.retain && !out.qos);
    assert(!strcmp(topic,"pump/set") && !strcmp(payload,R"({"run":true})"));
    device.observe(true,103,104);
    assert(!mirrored()); // Built but not published.
    assert(device.build(out,105)==MqttBuildResult::Ready);
    device.published();
    device.observe(true,99,110);
    assert(!mirrored());
    device.observe(true,111,112);
    assert(mirrored());
    device.tick(10111,true);
    assert(!mirrored() && device.readState().communicationLost);
    assert(device.build(out,10112)==MqttBuildResult::NoLongerNeeded);
    device.observe(true,10113,10114);
    assert(!mirrored());
    device.applyTarget({false,100},2);
    device.tick(10115,true);
    assert(device.build(out,10116)==MqttBuildResult::Ready && !strcmp(payload,R"({"run":false})"));
    device.published();
    device.observe(false,10117,10118);
    assert(!mirrored() && !device.readState().communicationLost);
    device.applyTarget({true,100},3);
    device.tick(10119,true);
    assert(device.build(out,10120)==MqttBuildResult::Ready);
    device.published();
    device.observe(true,10121,10122);
    assert(mirrored());
    // A Zigbee2MQTT relay can send hundreds of bytes of unrelated data.
    PoolDriverConfig light;
    assert(parsePoolDriverConfig(R"({"kind":4,"mqtt":{"command_topic":"lights/set","state_topic":"lights","state_key":"state","on":"{\"state\":\"ON\"}","off":"{\"state\":\"OFF\"}"}})", light, error, sizeof(error)));
    assert(!light.mirror);
    const auto report = std::string(R"({"device":{"name":")") + std::string(510, 'x') +
                        R"("},"state":"OFF","voltage":221})";
    assert(report.size() > 384 && report.size() < 1024);
    assert(parsePoolMqttState(light.mqtt, report.c_str(), running) && !running);
    MqttDeviceDriver lamp;
    lamp.attach(&broker);
    assert(lamp.begin(light, nullptr, nullptr, 24));
    lamp.applyTarget({false,100},1);
    lamp.tick(1,false);
    lamp.tick(100,true);
    assert(lamp.build(out,101)==MqttBuildResult::Ready && !strcmp(payload,R"({"state":"OFF"})"));
    lamp.published();
    // A conflicting report cannot supersede a pending safety OFF.
    assert(!lamp.observe(true,102,103,true));
    lamp.tick(5150,true); // OFF retry queued just before its confirmation.
    assert(!lamp.observe(false,5151,5152,true));
    lamp.tick(5200,true);
    assert(!lamp.readState().communicationLost && lamp.build(out,5201)==MqttBuildResult::NoLongerNeeded);
    assert(lamp.observe(true,5202,5203,true));
    lamp.tick(5204,true);
    assert(lamp.readState().applied.running && lamp.build(out,5205)==MqttBuildResult::NoLongerNeeded);
    assert(!lamp.observe(false,5201,5206,true)); // Out of order.
    assert(lamp.observe(false,5207,5208,true));
    auto managed = lamp;
    assert(!managed.observe(true,5209,5210,false)); // Managed output.
    managed.tick(10151,true); // Observe the five-second OFF retry interval.
    assert(managed.build(out,10152)==MqttBuildResult::Ready);
    lamp.applyTarget({true,100},2);
    lamp.tick(5300,true);
    assert(lamp.build(out,5301)==MqttBuildResult::Ready && !strcmp(payload,R"({"state":"ON"})"));
    lamp.published();
    lamp.observe(true,5302,5303);
    assert(lamp.readState().appliedValid);
    strcpy(light.mqtt.off,"stop");
    lamp.updateSettings(light.mqtt);
    lamp.tick(5400,true);
    assert(lamp.build(out,5401)==MqttBuildResult::NoLongerNeeded);
    lamp.applyTarget({false,100},3);
    lamp.tick(5500,true);
    assert(lamp.build(out,5501)==MqttBuildResult::Ready && !strcmp(payload,"stop"));
    MqttDeviceDriver rebound;
    rebound.attach(&broker);
    assert(rebound.begin(light, nullptr, nullptr, 24));
    rebound.waitForFirstRequest();
    rebound.applyTarget({false,100},1);
    rebound.tick(6000,true);
    assert(rebound.build(out,6001)==MqttBuildResult::NoLongerNeeded);
    rebound.observe(false,6002,6003);
    assert(rebound.readState().observedValid && !rebound.readState().appliedValid);
    rebound.applyTarget({true,100},2);
    rebound.tick(6004,true);
    assert(rebound.build(out,6005)==MqttBuildResult::Ready);
    connected=false;
    device.tick(10123,true);
    assert(!mirrored() && device.readState().communicationLost);
}

int main() {
    testMqttControl();
    PoolDriverConfig c; char error[100];
    assert(parsePoolDriverConfig("{\"kind\":0,\"outputs\":[0]}",c,error,sizeof(error)));
    assert(parsePoolDriverConfig("{\"kind\":1,\"outputs\":[8,9,10],\"steps\":[30,60,100],\"startup\":60}",c,error,sizeof(error)));
    assert(!parsePoolDriverConfig("{\"kind\":1,\"outputs\":[8,9],\"steps\":[60,30]}",c,error,sizeof(error)));
    assert(!parsePoolDriverConfig("{\"kind\":1,\"outputs\":[8,8],\"steps\":[60,100]}",c,error,sizeof(error)));
    assert(!parsePoolDriverConfig("{\"kind\":0,\"outputs\":[-1]}",c,error,sizeof(error)));
    assert(!parsePoolDriverConfig("{\"kind\":3,\"serial\":{\"baud\":-1}}",c,error,sizeof(error)));
    assert(!parsePoolDriverConfig("{\"kind\":3,\"serial\":{\"run\":{\"function\":208}}}",c,error,sizeof(error)));
    assert(parsePoolDriverConfig("{\"kind\":3,\"serial\":{\"protocol\":1,\"baud\":19200,\"run\":{\"function\":208},\"setpoint\":{\"function\":208},\"status\":{\"function\":195},\"feedback\":{\"function\":195},\"has_feedback\":true}}",c,error,sizeof(error)));
    assert(parsePoolDriverConfig("{\"kind\":2,\"outputs\":[256],\"flow_curve\":[[0,0],[50,800],[100,2400]]}",c,error,sizeof(error)));
    assert(c.flowPointCount==3);
    char encoded[POOL_DRIVER_CONFIG_BYTES]; PoolDriverConfig decoded;
    assert(serializePoolDriverConfig(c,encoded,sizeof(encoded)));
    assert(parsePoolDriverConfig(encoded,decoded,error,sizeof(error)) && decoded.flowPointCount==3);
    assert(parsePoolDriverConfig("{\"kind\":3,\"serial\":{\"baud\":19200}}",c,error,sizeof(error)));
    assert(serializePoolDriverConfig(c,encoded,sizeof(encoded)));
    assert(parsePoolDriverConfig(encoded,decoded,error,sizeof(error)) && decoded.serial.line.baud==19200);
    const char* pump = R"({"kind":3,"unit":3,"minimum":1200,"maximum":2900,"startup":2400,
      "serial":{"protocol":1,"baud":1200,"address":170,"control":1,"raw_step":50,"raw_rounding":1,
      "stop_value":1,"running_source":1,"running_threshold":1,"has_feedback":true,
      "setpoint":{"address":3001,"function":208,"layout":1},
      "feedback":{"address":2001,"function":195,"layout":0,"response":1}}})";
    assert(parsePoolDriverConfig(pump,c,error,sizeof(error)));
    assert(serializePoolDriverConfig(c,encoded,sizeof(encoded)));
    assert(parsePoolDriverConfig(encoded,decoded,error,sizeof(error)));
    assert(decoded.capabilities.unit == PoolSetpointUnit::Rpm && decoded.serial.rawStep == 50);
    assert(decoded.serial.control == PoolSerialControl::SetpointOrStop && decoded.serial.runningThreshold == 1);
    assert(decoded.serial.feedback.responseLayout == RegisterResponseLayout::AddressByteCount);
    const char* invalid[] = {
        R"({"kind":3,"serial":{"control":2}})", R"({"kind":3,"serial":{"raw_step":0}})",
        R"({"kind":3,"serial":{"feedback_type":2}})", R"({"kind":3,"serial":{"running_source":2}})",
        R"({"kind":3,"serial":{"raw_rounding":2}})", R"({"kind":3,"serial":{"telemetry_profile":2}})",
        R"({"kind":3,"serial":{"telemetry_stale_ms":-1}})",
        R"({"kind":3,"serial":{"run":{"response":1}}})",
        R"({"kind":3,"serial":{"run_modes":[{"label":"Eco","value":0}]}})",
        R"({"kind":3,"serial":{"run_modes":[{"label":"Eco","value":1},{"label":"Eco","value":2}]}})"
    };
    for (auto json : invalid) assert(!parsePoolDriverConfig(json,c,error,sizeof(error)));
    c = PoolDriverConfig{}; c.capabilities.kind = PoolControlKind::Rs485;
    c.serial.telemetryProfile = PoolTelemetryProfile::HeatPumpPoly;
    c.serial.feedbackType = PoolRegisterValueType::Signed16;
    c.serial.modes.count = POOL_MAX_RUN_MODES;
    for (uint8_t i = 0; i < POOL_MAX_RUN_MODES; ++i) {
        snprintf(c.serial.modes.options[i].label, sizeof(c.serial.modes.options[i].label), "Heat mode %u \\\"eco\\\"", i);
        c.serial.modes.options[i].value = i + 1;
    }
    assert(serializePoolDriverConfig(c,encoded,sizeof(encoded)));
    assert(parsePoolDriverConfig(encoded,decoded,error,sizeof(error)) && decoded.serial.modes.count == 8);
    assert(decoded.serial.telemetryProfile == PoolTelemetryProfile::HeatPumpPoly);
    char options[512], command[1024];
    assert(buildPoolModeHaTemplates(c.serial.modes, 7, options, sizeof(options), command, sizeof(command)));
    SpiRamJsonDocument doc(16384);
    assert(!deserializeJson(doc, options) && doc.size() == 8);
    assert(strcmp(doc[0].as<const char*>(), c.serial.modes.options[0].label) == 0);
    char wrapped[1100]; snprintf(wrapped, sizeof(wrapped), "{\"cmd_tpl\":\"%s\"}", command);
    assert(!deserializeJson(doc, wrapped));
    assert(strstr(doc["cmd_tpl"].as<const char*>(), "pooldevice.mode"));
    assert(!buildPoolModeHaTemplates(c.serial.modes, 7, options, 2, command, sizeof(command)));
    doc.clear(); auto root = doc.to<JsonObject>();
    PoolTelemetryState telemetry; telemetry.validBlocks = 1; telemetry.raw[0] = 1; telemetry.raw[10] = 0xFFCE;
    writePoolTelemetryJson(root, PoolTelemetryProfile::HeatPumpPoly, telemetry, true);
    assert(root["telemetry"]["high_pressure"].as<bool>() && !root["telemetry"]["low_pressure"].as<bool>());
    assert(root["telemetry"]["compressor_out"].as<float>() == -5);
    assert(root["telemetry"]["voltage"].as<float>() == 0);
    telemetry.validBlocks = 0;
    writePoolTelemetryJson(root, PoolTelemetryProfile::HeatPumpPoly, telemetry);
    assert(root["telemetry"]["voltage"].isNull());
    assert(!doc.overflowed());
    for (const char* path : {"docs/examples/rs485/aquagem-candidate.json", "docs/examples/rs485/heatpump-poly-candidate.json"}) {
        std::ifstream input(path);
        assert(input.good());
        const std::string json((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        assert(parsePoolDriverConfig(json.c_str(), c, error, sizeof(error)));
        assert(serializePoolDriverConfig(c, encoded, sizeof(encoded)));
        assert(parsePoolDriverConfig(encoded, decoded, error, sizeof(error)));
    }

    assert(parsePoolDriverConfig(R"({"kind":3,"serial":{"model":1},"mirror":true,"dependency_minimum":900,"dependency_confirmed":true,"dependencies":[[15,1500,false],[2,0,true]]})", c, error, sizeof(error)));
    assert(serializePoolDriverConfig(c, encoded, sizeof(encoded)));
    assert(parsePoolDriverConfig(encoded, decoded, error, sizeof(error)));
    assert(decoded.mirror && decoded.dependencyMinimum == 900 && decoded.requireConfirmedDependency);
    assert(decoded.dependencyOverrides == 0x8004 && decoded.dependencyConfirmed == 4 && decoded.dependencyLevels[15] == 1500);
    assert(!parsePoolDriverConfig(R"({"kind":0,"outputs":[0],"dependencies":[[24,0,true]]})", c, error, sizeof(error)));
    assert(!parsePoolDriverConfig(R"({"kind":0,"outputs":[0],"dependencies":[[0,0,true],[0,2,false]]})", c, error, sizeof(error)));
    for (uint8_t model : {1,2,3,4,5,6,7,8}) {
        const std::string json = "{\"kind\":3,\"serial\":{\"model\":" + std::to_string(model) + "}}";
        assert(parsePoolDriverConfig(json.c_str(),c,error,sizeof(error)));
        assert(uint8_t(c.serial.model) == model);
        assert(serializePoolDriverConfig(c,encoded,sizeof(encoded)));
        assert(!strstr(encoded,"function") && !strstr(encoded,"baud") && !strstr(encoded,"maximum"));
        assert(parsePoolDriverConfig(encoded,decoded,error,sizeof(error)));
        assert(decoded.serial.model == c.serial.model && decoded.serial.setpoint.function == c.serial.setpoint.function);
    }
    for (auto json : {R"({"kind":3,"serial":{"model":0}})", R"({"kind":3,"serial":{"model":9}})",
                     R"({"kind":3,"serial":{"model":1,"baud":9600}})"})
        assert(!parsePoolDriverConfig(json,c,error,sizeof(error)));
    assert(parsePoolDriverConfig(R"({"kind":3,"verified_flow_grace_ms":5000,"serial":{"model":2}})",c,error,sizeof(error)));
    assert(serializePoolDriverConfig(c,encoded,sizeof(encoded)));
    assert(parsePoolDriverConfig(encoded,decoded,error,sizeof(error)) && decoded.verifiedFlowGraceMs == 5000);
    for (const auto json : {R"({"kind":3,"verified_flow_grace_ms":60001,"serial":{"model":2}})",
                            R"({"kind":3,"verified_flow_grace_ms":5000,"serial":{"model":1}})"})
        assert(!parsePoolDriverConfig(json,c,error,sizeof(error)));
    puts("pool config tests passed");
}
