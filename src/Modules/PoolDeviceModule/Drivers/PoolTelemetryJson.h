#pragma once
#include <ArduinoJson.h>
#include "Core/Services/PoolSerialTelemetry.h"

inline void writePoolTelemetryJson(JsonObject root, PoolTelemetryProfile profile, const PoolTelemetryState& state,
                                   bool includeUnits = false)
{
    if (profile == PoolTelemetryProfile::None) return;
    const PoolTelemetryMap map = poolTelemetryMap(profile);
    auto values = root.createNestedObject("telemetry");
    for (size_t i = 0; i < map.fieldCount; ++i) {
        const auto& field = map.fields[i];
        if (!(state.validBlocks & (1U << field.block))) values[field.key] = nullptr;
        else if (field.mask) values[field.key] = poolTelemetryValue(state, field) != 0;
        else if (field.metric == EquipmentMetric::Current) values[field.key] = poolTelemetryValue(state, field);
        else values[field.key] = float(poolTelemetryValue(state, field));
    }
    if (profile == PoolTelemetryProfile::HeatPumpPoly) for (uint16_t reg = 501; reg <= 503; ++reg) {
        const uint8_t block = 0;
        const char* key = reg == 501 ? "alarm_501" : reg == 502 ? "alarm_502" : "alarm_503";
        if (!(state.validBlocks & (1U << block))) values[key] = nullptr;
        else values[key] = state.raw[reg - 500];
    }
    for (size_t i = 0; i < map.alarmCount; ++i) {
        const auto& alarm = map.alarms[i];
        if (!(state.validBlocks & (1U << map.alarmBlock))) values[alarm.key] = nullptr;
        else values[alarm.key] = (state.raw[alarm.index] & alarm.mask) != 0;
    }
    root["telemetry_error"] = state.error;
    if (includeUnits) {
        auto units = root.createNestedObject("telemetry_units");
        for (size_t i = 0; i < map.fieldCount; ++i)
            if (map.fields[i].unit[0]) units[map.fields[i].key] = map.fields[i].unit;
    }
}
