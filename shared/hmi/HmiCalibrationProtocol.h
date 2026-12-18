#pragma once
#include <stdint.h>

/** Probe calibration page of the 3.5-inch and common 5/7-inch HMIs (UART and UDP). */
namespace HmiCalibrationProtocol {
// Logical PAGE code. Native page 11 would otherwise read as the Alarm page (11).
inline constexpr uint8_t Page = 20;
inline constexpr uint8_t NativePage = 11;   // 5/7-inch HMI
inline constexpr uint8_t NativePage35 = 8;  // 3.5-inch HMI

enum Sensor : uint8_t { Ph, Orp, Pressure, WaterTemp, AirTemp, SensorCount };
// Reference operations carry the typed number as text after the packed byte.
enum Operation : uint8_t { Reset, Measure1, Measure2, Apply, Reference1, Reference2, OperationCount };

// Two significant digits of the "SFFMM" state record: sensor, flags, message.
enum Flag : uint8_t { HasMeasure1 = 1, HasReference1 = 2, HasMeasure2 = 4, HasReference2 = 8, CanApply = 16 };
enum Message : uint8_t {
    Reading = 0, NeedMeasure1 = 1, NeedReference1 = 2, NeedMeasure2 = 3, NeedReference2 = 4,
    NeedSingleMeasure = 5,
    Ready = 10, ReadyNarrow = 11, ReadyLargeOffset = 12, ReadyInverted = 13,
    NoValue = 20, Unsupported = 21, PointsTooClose = 22,
    Applied = 30, ApplyFailed = 31
};

inline constexpr uint8_t pack(uint8_t operation, uint8_t sensor) { return uint8_t(operation * 8U + sensor); }
inline bool decode(uint8_t packed, uint8_t& operation, uint8_t& sensor) {
    operation = packed / 8U;
    sensor = packed % 8U;
    return operation < OperationCount && sensor < SensorCount;
}
inline constexpr bool twoPoints(uint8_t sensor) { return sensor <= Pressure; }
}
