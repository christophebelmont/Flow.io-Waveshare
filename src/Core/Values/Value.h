#pragma once
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include "Core/Generated/EquipmentMetric_Generated.h"

using ValueId = uint16_t;
constexpr ValueId VALUE_INVALID = UINT16_MAX;
namespace ValueIds {
constexpr ValueId Analog = 0, Digital = 32, PulseRate = 48, Total = 64,
                  ConvertedRate = 80, Derived = 96;
// Stable analog ValueIds used for the historical pool probe display scales.
constexpr ValueId AnalogOrp = 0, AnalogPh = 1, AnalogPressure = 2,
                  AnalogWaterTemperature = 4, AnalogAirTemperature = 5;
constexpr uint8_t DerivedCapacity = 5;
// Keep existing persisted/history identities stable. Equipment metrics have their own range.
constexpr ValueId PoolTank = 112;
constexpr uint8_t PoolTankSlots = EquipmentValueSlots;
constexpr ValueId PoolUptime = PoolTank + 2 * EquipmentValueLegacySlots;
constexpr ValueId DigitalState = PoolUptime + EquipmentValueLegacySlots;
constexpr ValueId Equipment = EquipmentValueBase;
static_assert(Equipment == DigitalState + 16, "Existing value identities must remain stable");
constexpr uint8_t EquipmentStride = EquipmentValueStride;
constexpr ValueId ExtraTank = Equipment + EquipmentValueSlots * EquipmentStride;
constexpr ValueId ExtraUptime = ExtraTank + 2 * (PoolTankSlots - EquipmentValueLegacySlots);
constexpr uint16_t Capacity = ExtraUptime + (PoolTankSlots - EquipmentValueLegacySlots);
static_assert(EquipmentValueLegacySlots == 16 && EquipmentValueSlots >= EquipmentValueLegacySlots,
              "Keep the original 16-slot data banks stable");
constexpr bool isEquipment(ValueId id) { return id >= Equipment && id < ExtraTank; }
constexpr bool isDigitalState(ValueId id) { return id >= DigitalState && id < Equipment; }
constexpr bool isDerived(ValueId id) { return id >= Derived && id < Derived + DerivedCapacity; }
}
enum class ValueType : uint8_t { Bool, Int32, UInt32, UInt64, Float, Double };
enum class AggregationMode : uint8_t { Gauge, Rate, Counter };
enum class ValueQuality : uint8_t { Unknown, Valid, Invalid };
enum class ValueUnit : uint8_t { Unspecified, Pulse, PulsePerMinute };
union ValueNumber {
    bool b;
    int32_t i32;
    uint32_t u32;
    uint64_t u64;
    float f;
    double d;
    constexpr ValueNumber() : u64(0) {}
};
// Display unit text (e.g. "°C", "mV", "L"). Empty means no unit.
constexpr uint8_t UnitTextCapacity = 8;

inline void setValueUnit(char (&dest)[UnitTextCapacity], const char* unit) {
    size_t i = 0;
    if (unit) {
        for (; i + 1U < UnitTextCapacity && unit[i] != '\0'; ++i) dest[i] = unit[i];
    }
    dest[i] = '\0';
}

// Display/notification quantization: decimals kept for a value. Negative means
// no quantization (raw double). The stored value keeps full precision; only the
// change announcement and the published/displayed value use it.
constexpr int8_t VALUE_PRECISION_NONE = -1;
constexpr int8_t VALUE_PRECISION_MAX = 6;

inline double roundToPrecision(double value, int precision) {
    if (precision < 0) return value;
    if (precision > VALUE_PRECISION_MAX) precision = VALUE_PRECISION_MAX;
    double scale = 1.0;
    for (int i = 0; i < precision; ++i) scale *= 10.0;
    // At this magnitude a double has no fractional digits to round.
    if (!isfinite(value) || fabs(value) >= 0x1p52 / scale) return value;
    return round(value * scale) / scale;
}

struct ValueMetadata {
    ValueType type = ValueType::Float;
    AggregationMode aggregation = AggregationMode::Gauge;
    ValueUnit unit = ValueUnit::Unspecified;
    ValueId source = VALUE_INVALID;
    double scale = 1.0;
    double offset = 0.0;
    char displayUnit[UnitTextCapacity] = {0};
    int8_t precision = VALUE_PRECISION_NONE;
    uint32_t maxAgeMs = 0; // Zero: producer owns validity; otherwise expire centrally.
    bool history = true;
    bool usable = true; // User displays and formula sources; independent of production.
    // Display-only scale. This is independent of acquisition validity, alarm
    // thresholds, and actuator limits. Values are never clamped in the registry.
    bool hasDisplayRange = false;
    double displayMin = 0.0;
    double displayMax = 0.0;
    char name[64]{};
};

struct ValueDisplayRange {
    bool hasRange = false;
    double min = 0.0;
    double max = 0.0;
};

inline bool validDisplayRange(double min, double max) {
    return isfinite(min) && isfinite(max) && min < max;
}

// Historical display scales for the four measured probes. IDs are persistent
// ValueIds; labels and runtime UI positions are intentionally not involved.
inline ValueDisplayRange defaultValueDisplayRange(ValueId id) {
    switch (id) {
        case ValueIds::AnalogOrp: return {true, 350.0, 900.0}; // ORP (mV)
        case ValueIds::AnalogPh: return {true, 6.4, 8.4};      // pH
        case ValueIds::AnalogWaterTemperature: return {true, 0.0, 40.0}; // °C
        case ValueIds::AnalogAirTemperature: return {true, -10.0, 45.0}; // °C
        default: return {};
    }
}
struct ValueSnapshot {
    ValueNumber value{};
    uint64_t timestampMs = 0;
    uint32_t sequence = 0;
    uint32_t generation = 0;
    ValueQuality quality = ValueQuality::Unknown;
    // Finite difference since the previous observation, before rounding the
    // published absolute value. Invalid across initialization/recalibration/reset.
    double delta = 0;
    bool deltaValid = false;
    // Quality transitions can occur after the last acquisition (expiration).
    uint64_t qualityChangedAtMs = 0;
};
inline double valueAsDouble(ValueType type, const ValueNumber& value) {
    switch (type) {
        case ValueType::Bool: return value.b ? 1.0 : 0.0;
        case ValueType::Int32: return value.i32;
        case ValueType::UInt32: return value.u32;
        case ValueType::UInt64: return static_cast<double>(value.u64);
        case ValueType::Float: return value.f;
        case ValueType::Double: return value.d;
    }
    return NAN;
}
inline bool valueEqual(ValueType type, const ValueNumber& a, const ValueNumber& b) {
    switch (type) {
        case ValueType::Bool: return a.b == b.b;
        case ValueType::Int32: return a.i32 == b.i32;
        case ValueType::UInt32: return a.u32 == b.u32;
        case ValueType::UInt64: return a.u64 == b.u64;
        case ValueType::Float: return a.f == b.f;
        case ValueType::Double: return a.d == b.d;
    }
    return false;
}
