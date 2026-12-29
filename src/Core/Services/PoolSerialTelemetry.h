#pragma once
#include <stdint.h>
#include <stddef.h>
#include "Core/Generated/EquipmentMetric_Generated.h"

enum class PoolTelemetryProfile : uint8_t { None, HeatPumpPoly, InverProV1, InverProV15, SpeckBadu, EmauxSpv, Phnix, Fairland };
constexpr uint8_t POOL_TELEMETRY_BLOCKS = 4;
constexpr uint8_t POOL_TELEMETRY_REGISTERS = 26;

struct PoolTelemetryState {
    uint16_t raw[POOL_TELEMETRY_REGISTERS]{};
    uint32_t readAtMs[POOL_TELEMETRY_BLOCKS]{};
    uint8_t validBlocks = 0;
    uint8_t error = 0;
};
struct PoolTelemetryBlock {
    uint16_t address;
    uint8_t count; // 16-bit values; discrete inputs are packed by 16.
    uint8_t offset;
    uint8_t function = 0; // Zero selects the profile's read function.
};
struct PoolTelemetryField {
    const char* key;
    const char* label;
    const char* unit;
    uint8_t block;
    uint8_t index;
    uint16_t mask; // Nonzero selects a boolean flag; zero selects a numeric register.
    bool signedValue;
    float scale; // Negative on a flag: published inverted.
    EquipmentMetric metric;
    float bias = 0; // Added after scaling.
};

/** Register map from Polytropic external gateway specification v6. */
inline constexpr PoolTelemetryBlock kHeatPumpPolyBlocks[] = {
    {500, 24, 0}, {1000, 2, 24}
};
constexpr uint8_t POOL_HEATPUMP_POLY_BLOCKS = sizeof(kHeatPumpPolyBlocks) / sizeof(kHeatPumpPolyBlocks[0]);
static_assert(POOL_HEATPUMP_POLY_BLOCKS == 2);
static_assert(kHeatPumpPolyBlocks[0].offset + kHeatPumpPolyBlocks[0].count <= POOL_TELEMETRY_REGISTERS);
static_assert(kHeatPumpPolyBlocks[1].offset + kHeatPumpPolyBlocks[1].count <= POOL_TELEMETRY_REGISTERS);
// Register 501 bit 14 (FLO). Retain an asserted alarm until a successful
// read clears it, including while the telemetry block is stale.
inline bool poolFlowProtectionActive(const PoolTelemetryState& telemetry)
{
    return (telemetry.raw[1] & 0x4000U) != 0;
}
inline constexpr PoolTelemetryField kHeatPumpPolyFields[] = {
    {"high_pressure", "High pressure", "", 0, 0, 0x0001, false, 1, EquipmentMetric::HighPressure},
    {"low_pressure", "Low pressure", "", 0, 0, 0x0002, false, 1, EquipmentMetric::LowPressure},
    {"water_flow", "Water flow", "", 0, 0, 0x0008, false, 1, EquipmentMetric::WaterFlow},
    {"water_pump", "Water pump", "", 0, 0, 0x0020, false, 1, EquipmentMetric::WaterPump},
    {"electric_heater", "Electric heater", "", 0, 0, 0x0040, false, 1, EquipmentMetric::ElectricHeater},
    {"four_way_valve", "Four-way valve", "", 0, 0, 0x0080, false, 1, EquipmentMetric::FourWayValve},
    {"bottom_plate", "Bottom plate", "", 0, 0, 0x0100, false, 1, EquipmentMetric::BottomPlate},
    {"compressor_heater", "Compressor heater", "", 0, 0, 0x0200, false, 1, EquipmentMetric::CompressorHeater},
    {"defrost", "Defrost", "", 0, 3, 0x8000, false, 1, EquipmentMetric::Defrost},
    {"compressor_out", "Compressor outlet", "°C", 0, 10, 0, true, .1f, EquipmentMetric::CompressorOut},
    {"compressor_in", "Compressor inlet", "°C", 0, 11, 0, true, .1f, EquipmentMetric::CompressorIn},
    {"water_in", "Water inlet", "°C", 0, 12, 0, true, .1f, EquipmentMetric::WaterIn},
    {"water_out", "Water outlet", "°C", 0, 13, 0, true, .1f, EquipmentMetric::WaterOut},
    {"coil", "Coil", "°C", 0, 14, 0, true, .1f, EquipmentMetric::Coil},
    {"ambient", "Ambient", "°C", 0, 15, 0, true, .1f, EquipmentMetric::Ambient},
    {"ipm", "IPM", "°C", 0, 16, 0, true, .1f, EquipmentMetric::Ipm},
    {"voltage", "Voltage", "V", 0, 21, 0, false, 1, EquipmentMetric::Voltage},
    {"current", "Current", "A", 0, 22, 0, false, .1f, EquipmentMetric::Current},
    {"compressor_fault", "Compressor fault", "", 0, 23, 0, false, 1, EquipmentMetric::CompressorFault},
    {"control_word", "Control word", "", 1, 24, 0, false, 1, EquipmentMetric::ControlWord},
    {"temperature_setpoint", "Temperature setpoint", "°C", 1, 25, 0, true, .1f, EquipmentMetric::TemperatureSetpoint},
    {"fan_1_speed", "Fan 1 speed (raw)", "rpm", 0, 6, 0, false, 1, EquipmentMetric::Fan1Speed},
    {"fan_2_speed", "Fan 2 speed (raw)", "rpm", 0, 7, 0, false, 1, EquipmentMetric::Fan2Speed},
    {"fan_1_level", "Fan 1 level", "", 0, 8, 0, false, 1, EquipmentMetric::Fan1Level},
    {"fan_2_level", "Fan 2 level", "", 0, 9, 0, false, 1, EquipmentMetric::Fan2Level},
    {"compressor_target_frequency", "Compressor target frequency", "Hz", 0, 17, 0, false, 1, EquipmentMetric::CompressorTargetFrequency},
    {"compressor_frequency", "Compressor frequency", "Hz", 0, 18, 0, false, 1, EquipmentMetric::CompressorFrequency},
    {"compressor_run_time", "Compressor run time", "min", 0, 19, 0, false, 1, EquipmentMetric::CompressorRunTime},
    {"compressor_stop_time", "Compressor stop time", "min", 0, 20, 0, false, 1, EquipmentMetric::CompressorStopTime},
    {"eev_1_opening", "EEV 1 opening", "", 0, 4, 0, false, 1, EquipmentMetric::Eev1Opening},
    {"eev_2_opening", "EEV 2 opening", "", 0, 5, 0, false, 1, EquipmentMetric::Eev2Opening}
};
inline constexpr size_t POOL_TELEMETRY_FIELDS = sizeof(kHeatPumpPolyFields) / sizeof(kHeatPumpPolyFields[0]);

struct PoolTelemetryAlarmField {
    const char* key;
    uint8_t index;
    uint16_t mask;
};
inline constexpr PoolTelemetryAlarmField kHeatPumpPolyAlarmFields[] = {
    {"fault_water_inlet", 1, 0x0001}, {"fault_water_outlet", 1, 0x0002},
    {"fault_coil_sensor", 1, 0x0004}, {"fault_ambient_sensor", 1, 0x0008},
    {"protection_ambient_low", 1, 0x0010}, {"fault_discharge_sensor", 1, 0x0020},
    {"fault_suction_sensor", 1, 0x0040}, {"protection_delta_t_high", 1, 0x0080},
    {"protection_delta_t_high_3x", 1, 0x0100}, {"protection_overcool", 1, 0x0200},
    {"protection_high_pressure", 1, 0x0400}, {"protection_high_pressure_3x", 1, 0x0800},
    {"protection_low_pressure", 1, 0x1000}, {"protection_low_pressure_3x", 1, 0x2000},
    {"protection_water_flow", 1, 0x4000}, {"protection_antifreeze", 1, 0x8000},
    {"fault_discharge_temperature_high", 2, 0x0001}, {"fault_ac_voltage", 2, 0x0002},
    {"fault_dc_current", 2, 0x0004}, {"fault_ac_current", 2, 0x0008},
    {"fault_compressor_overcurrent", 2, 0x0010}, {"fault_ipm_overheat", 2, 0x0020},
    {"fault_ipm", 2, 0x0040}, {"fault_compressor_driver", 2, 0x0080},
    {"fault_fan_1", 2, 0x0100}, {"fault_driver_communication", 2, 0x0400},
    {"fault_main_pcb_communication", 3, 0x0001}, {"fault_eeprom", 3, 0x0002}
};
inline constexpr size_t POOL_TELEMETRY_ALARMS = sizeof(kHeatPumpPolyAlarmFields) / sizeof(kHeatPumpPolyAlarmFields[0]);

/** Aquagem RS485 Modbus protocol. Registers 2001-2004 are the pump's feedback read;
 *  registers 2007-2009 only exist in protocol V1.5 and are polled separately. */
constexpr uint8_t POOL_INVERPRO_FAULTS = 0;
constexpr uint8_t POOL_INVERPRO_STATUS = 1;
constexpr uint8_t POOL_INVERPRO_CAPACITY = 2;
// V1.5 also answers 2018-2020 and 3001 (IP30S tests, December 2026); reads stay at 8 registers or fewer.
inline constexpr PoolTelemetryBlock kInverProBlocks[] = {
    {2001, 4, 0}, {2007, 3, 4}, {2018, 3, 7}, {3001, 1, 10}
};
static_assert(sizeof(kInverProBlocks) / sizeof(kInverProBlocks[0]) <= POOL_TELEMETRY_BLOCKS);
// These readings have no catalogue identity: every metric of the equipment bank is allocated.
constexpr EquipmentMetric POOL_TELEMETRY_NO_METRIC = EquipmentMetric(0xFF);
// The V1 pump exposes the first field only.
inline constexpr PoolTelemetryField kInverProFields[] = {
    {"power", "Power", "W", 0, 3, 0, false, 1, POOL_TELEMETRY_NO_METRIC},
    {"energy", "Energy", "kWh", 1, 4, 0, false, .001f, POOL_TELEMETRY_NO_METRIC},
    {"mode_code", "Mode code", "", 1, 5, 0, false, 1, POOL_TELEMETRY_NO_METRIC},
    {"software_version", "Software version", "", 1, 6, 0, false, 1, POOL_TELEMETRY_NO_METRIC},
    // Meanings inferred from IP30S measurements, not from the manufacturer's protocol.
    {"mains_voltage", "Mains voltage", "V", 2, 7, 0, false, 1, EquipmentMetric::Voltage},
    {"current", "Current", "A", 2, 8, 0, false, .1f, EquipmentMetric::Current},
    {"internal_temperature", "Internal temperature", "°C", 2, 9, 0, true, 1, EquipmentMetric::Ipm},
    {"applied_setpoint", "Applied setpoint", "%", 3, 10, 0, false, 1, POOL_TELEMETRY_NO_METRIC}
};
// Manufacturer fault word, protocol V1 (RS485 Modbus protocol, 2023).
inline constexpr PoolTelemetryAlarmField kInverProV1AlarmFields[] = {
    {"pump_fault_dc_voltage", POOL_INVERPRO_FAULTS, 0x0001}, {"pump_fault_ac_current_sampling", POOL_INVERPRO_FAULTS, 0x0002},
    {"pump_fault_phase_loss", POOL_INVERPRO_FAULTS, 0x0004}, {"pump_fault_drive", POOL_INVERPRO_FAULTS, 0x0008},
    {"pump_fault_heatsink_sensor", POOL_INVERPRO_FAULTS, 0x0010}, {"pump_fault_heatsink_overheat", POOL_INVERPRO_FAULTS, 0x0020},
    {"pump_fault_overcurrent", POOL_INVERPRO_FAULTS, 0x0040}, {"pump_fault_input_voltage", POOL_INVERPRO_FAULTS, 0x0080},
    {"pump_fault_no_water", POOL_INVERPRO_FAULTS, 0x0100}, {"pump_fault_display_communication", POOL_INVERPRO_FAULTS, 0x0200},
    {"pump_fault_display_eeprom", POOL_INVERPRO_FAULTS, 0x0400}, {"pump_fault_clock", POOL_INVERPRO_FAULTS, 0x0800},
    {"pump_fault_main_eeprom", POOL_INVERPRO_FAULTS, 0x1000}, {"pump_fault_motor_current", POOL_INVERPRO_FAULTS, 0x2000},
    {"pump_fault_motor_overload", POOL_INVERPRO_FAULTS, 0x4000}, {"pump_fault_pfc", POOL_INVERPRO_FAULTS, 0x8000}
};
// Protocol V1.5 reassigns every bit; bit 0 is not documented.
inline constexpr PoolTelemetryAlarmField kInverProV15AlarmFields[] = {
    {"pump_fault_communication", POOL_INVERPRO_FAULTS, 0x0002}, {"pump_fault_no_water", POOL_INVERPRO_FAULTS, 0x0004},
    {"pump_fault_clock", POOL_INVERPRO_FAULTS, 0x0008}, {"pump_fault_display_eeprom", POOL_INVERPRO_FAULTS, 0x0010},
    {"pump_fault_circuit_board", POOL_INVERPRO_FAULTS, 0x0020}, {"pump_fault_motor_overload", POOL_INVERPRO_FAULTS, 0x0040},
    {"pump_fault_pfc", POOL_INVERPRO_FAULTS, 0x0080}, {"pump_fault_dc_voltage", POOL_INVERPRO_FAULTS, 0x0100},
    {"pump_fault_ac_current_sampling", POOL_INVERPRO_FAULTS, 0x0200}, {"pump_fault_phase_loss", POOL_INVERPRO_FAULTS, 0x0400},
    {"pump_fault_drive", POOL_INVERPRO_FAULTS, 0x0800}, {"pump_fault_heatsink_sensor", POOL_INVERPRO_FAULTS, 0x1000},
    {"pump_fault_heatsink_overheat", POOL_INVERPRO_FAULTS, 0x2000}, {"pump_fault_overcurrent", POOL_INVERPRO_FAULTS, 0x4000},
    {"pump_fault_input_voltage", POOL_INVERPRO_FAULTS, 0x8000}
};

// Speck BADU VS: zero-based addresses of registers 40006 (error) and 40016 (mains power).
inline constexpr PoolTelemetryBlock kSpeckBaduBlocks[] = {{40005, 1, 0}, {40015, 1, 1}};
inline constexpr PoolTelemetryField kSpeckBaduFields[] = {
    {"power", "Power", "W", 1, 1, 0, false, 1, POOL_TELEMETRY_NO_METRIC},
    {"fault_code", "Fault code", "", 0, 0, 0, false, 1, POOL_TELEMETRY_NO_METRIC}
};
// Emaux SPV/EPV input registers: 4 fault flag, 5 fault code, 2 power.
// Code 0 is a real fault (OC1): only the flag tells whether the code applies.
inline constexpr PoolTelemetryBlock kEmauxSpvBlocks[] = {{4, 2, 0}, {2, 1, 2}};
inline constexpr PoolTelemetryField kEmauxSpvFields[] = {
    {"power", "Power", "W", 1, 2, 0, false, 1, POOL_TELEMETRY_NO_METRIC},
    {"fault_code", "Fault code", "", 0, 1, 0, false, 1, POOL_TELEMETRY_NO_METRIC}
};
inline constexpr PoolTelemetryAlarmField kEmauxSpvAlarmFields[] = {{"pump_fault_active", 0, 0x0001}};

/** PHNIX PC1002/PC1004 boards, central-control port CN13. Register map:
 *  manufacturer sheet "PC1002 with Centralized", checked by owners on EvoHeat and VBIV units. */
inline constexpr PoolTelemetryBlock kPhnixBlocks[] = {
    {2034, 1, 0}, {2074, 4, 1}, {2019, 4, 5}, {2045, 6, 9}
};
inline constexpr PoolTelemetryField kPhnixFields[] = {
    {"water_flow", "Water flow", "", 0, 0, 0x0004, false, -1, EquipmentMetric::WaterFlow}, // 1 = switch open.
    {"compressor_running", "Compressor running", "", 2, 5, 0x0001, false, 1, POOL_TELEMETRY_NO_METRIC},
    {"water_pump", "Water pump", "", 2, 5, 0x0008, false, 1, EquipmentMetric::WaterPump},
    {"four_way_valve", "Four-way valve", "", 2, 5, 0x0010, false, 1, EquipmentMetric::FourWayValve},
    {"defrost", "Defrost", "", 1, 1, 0x8000, false, 1, EquipmentMetric::Defrost},
    {"water_in", "Water inlet", "°C", 3, 10, 0, true, .1f, EquipmentMetric::WaterIn},
    {"water_out", "Water outlet", "°C", 3, 11, 0, true, .1f, EquipmentMetric::WaterOut},
    {"ambient", "Ambient", "°C", 3, 13, 0, true, .1f, EquipmentMetric::Ambient},
    {"coil", "Coil", "°C", 3, 12, 0, true, .1f, EquipmentMetric::Coil},
    {"compressor_in", "Compressor inlet", "°C", 3, 9, 0, true, .1f, EquipmentMetric::CompressorIn},
    {"compressor_out", "Compressor outlet", "°C", 3, 14, 0, true, .1f, EquipmentMetric::CompressorOut},
    {"compressor_frequency", "Compressor frequency", "Hz", 2, 7, 0, false, 1, EquipmentMetric::CompressorFrequency},
    {"current", "Current", "A", 2, 8, 0, false, .1f, EquipmentMetric::Current},
    {"eev_1_opening", "EEV 1 opening", "", 2, 6, 0, false, 1, EquipmentMetric::Eev1Opening},
    {"fault_word_2", "Fault word 2075", "", 1, 2, 0, false, 1, POOL_TELEMETRY_NO_METRIC},
    {"fault_word_3", "Fault word 2076", "", 1, 3, 0, false, 1, POOL_TELEMETRY_NO_METRIC}
};
inline constexpr PoolTelemetryAlarmField kPhnixAlarmFields[] = {
    {"hp_sensor_water_in", 1, 0x0001},
    {"hp_sensor_water_out", 1, 0x0002},
    {"hp_sensor_ambient", 1, 0x0004},
    {"hp_sensor_coil", 1, 0x0008},
    {"hp_sensor_suction", 1, 0x0010},
    {"hp_sensor_discharge", 1, 0x0020},
    {"hp_compressor_overcurrent", 1, 0x0040},
    {"hp_high_pressure", 1, 0x0080},
    {"hp_low_pressure", 1, 0x0100},
    {"hp_water_flow", 1, 0x0200},
    {"hp_antifreeze", 1, 0x1C00},
    {"hp_discharge_temperature", 1, 0x2000},
    {"hp_delta_t", 1, 0x4000},
    {"hp_lockout", 2, 0x003F},
    {"hp_inverter", 2, 0xFFC0},
    {"hp_power", 3, 0xFFFF},
    {"hp_fan", 4, 0x003C}
};
/** Fairland MWH216/MWH298 boards. Discrete inputs 48-95 are the error bits E0...Fb;
 *  input registers are read in the vendor's blocks of three. Temperature = raw / 2 - 30. */
inline constexpr PoolTelemetryBlock kFairlandBlocks[] = {
    {48, 3, 0, 2}, {3, 3, 3}, {9, 3, 6}, {0, 3, 9}
};
inline constexpr PoolTelemetryField kFairlandFields[] = {
    {"water_in", "Water inlet", "°C", 1, 3, 0, false, .5f, EquipmentMetric::WaterIn, -30},
    {"water_out", "Water outlet", "°C", 1, 4, 0, false, .5f, EquipmentMetric::WaterOut, -30},
    {"ambient", "Ambient", "°C", 1, 5, 0, false, .5f, EquipmentMetric::Ambient, -30},
    {"coil", "Coil", "°C", 2, 6, 0, false, .5f, EquipmentMetric::Coil, -30},
    {"compressor_load", "Compressor load", "%", 3, 9, 0, false, 1, POOL_TELEMETRY_NO_METRIC},
    {"compressor_frequency", "Compressor frequency", "Hz", 2, 7, 0, false, 1, EquipmentMetric::CompressorFrequency},
    {"compressor_target_frequency", "Compressor target frequency", "Hz", 3, 10, 0, false, 1, EquipmentMetric::CompressorTargetFrequency},
    {"current", "Current", "A", 2, 8, 0, false, .1f, EquipmentMetric::Current},
    {"pfc_voltage", "PFC voltage", "V", 3, 11, 0, false, 1, POOL_TELEMETRY_NO_METRIC}
};
inline constexpr PoolTelemetryAlarmField kFairlandAlarmFields[] = {
    {"hp_high_pressure", 0, 0x0002},
    {"hp_low_pressure", 0, 0x0004},
    {"hp_water_flow", 0, 0x0008},
    {"hp_phase", 0, 0x0010},
    {"hp_supply", 0, 0x0020},
    {"hp_delta_t", 0, 0x0040},
    {"hp_outlet_temperature", 0, 0x0080},
    {"hp_discharge_temperature", 0, 0x0100},
    {"hp_overheat", 0, 0x0400},
    {"hp_ambient_range", 0, 0x0800},
    {"hp_antifreeze", 0, 0x2000},
    {"hp_communication", 1, 0x0001},
    {"hp_sensor_water_in", 1, 0x0002},
    {"hp_sensor_water_out", 1, 0x0004},
    {"hp_sensor_discharge", 1, 0x0008},
    {"hp_sensor_coil", 1, 0x0050},
    {"hp_sensor_suction", 1, 0x0020},
    {"hp_sensor_ambient", 1, 0x0080},
    {"hp_sensor_other", 1, 0x0300},
    {"hp_memory", 1, 0x0400},
    {"hp_inverter", 2, 0x01FE},
    {"hp_fan", 2, 0x0200},
    {"hp_power", 2, 0x0C00}
};
static_assert(sizeof(kPhnixBlocks) / sizeof(kPhnixBlocks[0]) == POOL_TELEMETRY_BLOCKS &&
              sizeof(kFairlandBlocks) / sizeof(kFairlandBlocks[0]) == POOL_TELEMETRY_BLOCKS);

/** Local flow evidence, always held in telemetry block 0. */
inline bool poolHeaterFlowDetected(PoolTelemetryProfile profile, const PoolTelemetryState& t)
{
    switch (profile) {
        case PoolTelemetryProfile::Phnix: return !(t.raw[0] & 0x0004U);    // Flow switch closed.
        case PoolTelemetryProfile::Fairland: return !(t.raw[0] & 0x0008U); // No E3 protection.
        default: return !poolFlowProtectionActive(t) && (t.raw[0] & 0x0008U);
    }
}

/** Everything the driver and the JSON writers need to know about one telemetry profile. */
struct PoolTelemetryMap {
    const PoolTelemetryBlock* blocks = nullptr;
    uint8_t blockCount = 0;
    uint8_t firstPolledBlock = 0; // Earlier blocks are filled by the regular feedback read.
    const PoolTelemetryField* fields = nullptr;
    size_t fieldCount = 0;
    const PoolTelemetryAlarmField* alarms = nullptr;
    size_t alarmCount = 0;
    uint8_t function = 3;
    uint8_t alarmBlock = 0;
    constexpr bool polled() const { return firstPolledBlock < blockCount; }
};
inline constexpr PoolTelemetryMap poolTelemetryMap(PoolTelemetryProfile profile)
{
    switch (profile) {
        case PoolTelemetryProfile::HeatPumpPoly:
            return {kHeatPumpPolyBlocks, POOL_HEATPUMP_POLY_BLOCKS, 0, kHeatPumpPolyFields, POOL_TELEMETRY_FIELDS,
                    kHeatPumpPolyAlarmFields, POOL_TELEMETRY_ALARMS};
        case PoolTelemetryProfile::InverProV1:
            return {kInverProBlocks, 1, 1, kInverProFields, 1, kInverProV1AlarmFields,
                    sizeof(kInverProV1AlarmFields) / sizeof(kInverProV1AlarmFields[0])};
        case PoolTelemetryProfile::InverProV15:
            return {kInverProBlocks, 4, 1, kInverProFields, sizeof(kInverProFields) / sizeof(kInverProFields[0]),
                    kInverProV15AlarmFields, sizeof(kInverProV15AlarmFields) / sizeof(kInverProV15AlarmFields[0])};
        case PoolTelemetryProfile::SpeckBadu:
            return {kSpeckBaduBlocks, 2, 0, kSpeckBaduFields, 2, nullptr, 0};
        case PoolTelemetryProfile::EmauxSpv:
            return {kEmauxSpvBlocks, 2, 0, kEmauxSpvFields, 2, kEmauxSpvAlarmFields, 1, 4};
        case PoolTelemetryProfile::Phnix:
            return {kPhnixBlocks, POOL_TELEMETRY_BLOCKS, 0, kPhnixFields, sizeof(kPhnixFields) / sizeof(kPhnixFields[0]),
                    kPhnixAlarmFields, sizeof(kPhnixAlarmFields) / sizeof(kPhnixAlarmFields[0]), 3, 1};
        case PoolTelemetryProfile::Fairland:
            return {kFairlandBlocks, POOL_TELEMETRY_BLOCKS, 0, kFairlandFields, sizeof(kFairlandFields) / sizeof(kFairlandFields[0]),
                    kFairlandAlarmFields, sizeof(kFairlandAlarmFields) / sizeof(kFairlandAlarmFields[0]), 4};
        case PoolTelemetryProfile::None: break;
    }
    return {};
}

inline int32_t poolRegisterNumber(uint16_t raw, bool signedValue)
{
    return signedValue && raw >= 0x8000U ? int32_t(raw) - 65536 : int32_t(raw);
}
inline double poolTelemetryValue(const PoolTelemetryState& state, const PoolTelemetryField& field)
{
    const uint16_t raw = state.raw[field.index];
    if (field.mask) return ((raw & field.mask) != 0) != (field.scale < 0) ? 1.0 : 0.0;
    const int32_t registerValue = poolRegisterNumber(raw, field.signedValue);
    // The Polytropic current register is in tenths of an ampere. Dividing
    // the integer value in double precision avoids leaking float 0.1f noise
    // (e.g. 4.099999905 instead of 4.1) into MQTT and Home Assistant.
    if (field.metric == EquipmentMetric::Current) return double(registerValue) / 10.0;
    return registerValue * field.scale + field.bias;
}
