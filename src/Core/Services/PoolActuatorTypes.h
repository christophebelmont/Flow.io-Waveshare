#pragma once
#include "IIO.h"
#include "IModbusMaster.h"
#include "PoolSerialTelemetry.h"

constexpr uint8_t POOL_MAX_SPEED_STEPS = 6;
constexpr uint8_t POOL_MAX_RUN_MODES = 8;
enum class PoolControlKind : uint8_t { Relay, Discrete, Analog, Rs485, Mqtt };
enum class PoolSetpointUnit : uint8_t { SpeedPercent, PowerPercent, Celsius, Rpm };
inline const char* poolSetpointUnitSymbol(PoolSetpointUnit unit)
{
    switch (unit) {
        case PoolSetpointUnit::SpeedPercent:
        case PoolSetpointUnit::PowerPercent: return "%";
        case PoolSetpointUnit::Celsius: return "°C";
        case PoolSetpointUnit::Rpm: return "rpm";
    }
    return "";
}
// Persisted as a number in the driver configuration: append only.
enum class PoolSerialModel : uint8_t { Custom, AquaGem, Polytropic, InverProV1, InverProV15, SpeckBadu, EmauxSpv, Phnix, Fairland };
/** PHNIX and Fairland heat pumps: on/off, mode and one temperature setpoint per mode in separate registers. */
constexpr bool poolSerialSeparateModeHeatPump(PoolSerialModel model)
{
    return model == PoolSerialModel::Phnix || model == PoolSerialModel::Fairland;
}
constexpr bool poolSerialHeatPump(PoolSerialModel model)
{
    return model == PoolSerialModel::Polytropic || poolSerialSeparateModeHeatPump(model);
}
/** Speck BADU VS and Emaux SPV/EPV pumps: standard Modbus, speed in rpm, separate run register. */
constexpr bool poolSerialRpmPump(PoolSerialModel model)
{
    return model == PoolSerialModel::SpeckBadu || model == PoolSerialModel::EmauxSpv;
}
/** Aquagem InverPro pumps: standard Modbus, capacity in %, same registers in both protocol versions. */
constexpr bool poolSerialInverPro(PoolSerialModel model)
{
    return model == PoolSerialModel::InverProV1 || model == PoolSerialModel::InverProV15;
}
enum class PoolSerialControl : uint8_t { SeparateRun, SetpointOrStop };
enum class PoolRunningSource : uint8_t { StatusMask, FeedbackThreshold, DeviceStatus };
enum class PoolRegisterValueType : uint8_t { Unsigned16, Signed16 };
enum class PoolRawRounding : uint8_t { Nearest, Down };
enum class PoolFeedbackQuality : uint8_t { Unknown, Estimated, Confirmed, Stale };
enum class PoolCommandPhase : uint8_t { Idle, Pending, Applied, Failed, Frozen, Confirming, Expired, VerifyingWrite };
// Confirming: the device acknowledged the command, but fresh feedback has not
// yet reached its target. Feedback quality describes the reading, not the command.

struct PoolDeviceTarget {
    bool running = false;
    float setpoint = 100;
    uint8_t mode = 0;
};
struct PoolRunMode {
    char label[24]{};
    uint16_t value = 0;
};
struct PoolRunModes {
    uint8_t count = 0;
    PoolRunMode options[POOL_MAX_RUN_MODES]{};
};
struct PoolDeviceFeedback {
    // For serial devices, this is the wire-normalized, acknowledged target.
    // With feedback enabled, phase == Applied requires fresh matching feedback.
    // Without feedback, quality remains Estimated after acknowledgement.
    PoolDeviceTarget applied{};
    PoolDeviceTarget observed{};
    bool appliedValid = false;
    bool observedValid = false;
    bool online = false;
    PoolFeedbackQuality quality = PoolFeedbackQuality::Unknown;
    PoolCommandPhase phase = PoolCommandPhase::Idle;
    uint32_t appliedRevision = 0;
    uint32_t observedAtMs = 0;
    uint32_t changedAtMs = 0;
    uint16_t error = 0;
    // Independent of device faults and of the last confirmed values.
    bool communicationDegraded = false;
    bool communicationFresh = false;
    // Set only after the configured freshness window expires. A transient
    // failed transaction can therefore coexist with a still-fresh observation.
    bool communicationLost = false;
    bool hasObservation = false;
    uint16_t deviceFaults = 0;
    PoolTelemetryState telemetry{};
};
struct PoolDeviceCapabilities {
    PoolControlKind kind = PoolControlKind::Relay;
    PoolSetpointUnit unit = PoolSetpointUnit::SpeedPercent;
    float minimum = 0;
    float maximum = 100;
    float startup = 100;
    uint8_t stepCount = 0;
    float steps[POOL_MAX_SPEED_STEPS]{};
};

/** Register operations describe the wire format as well as its function byte. */
struct PoolRegisterOperation {
    uint16_t address = 0;
    uint8_t function = 3;
    RegisterOperation operation = RegisterOperation::Read;
    RegisterResponseLayout responseLayout = RegisterResponseLayout::Standard;
};
struct PoolSerialConfig {
    PoolSerialModel model = PoolSerialModel::Custom;
    SerialLineProfile line{};
    RegisterWireProtocol protocol = RegisterWireProtocol::ModbusRtu;
    uint8_t address = 1;
    PoolRegisterOperation run{0, 6, RegisterOperation::WriteSingle};
    PoolRegisterOperation setpoint{1, 6, RegisterOperation::WriteSingle};
    PoolRegisterOperation status{0, 3, RegisterOperation::Read};
    PoolRegisterOperation feedback{1, 3, RegisterOperation::Read};
    bool hasFeedback = false;
    PoolSerialControl control = PoolSerialControl::SeparateRun;
    PoolRunningSource runningSource = PoolRunningSource::StatusMask;
    PoolRegisterValueType feedbackType = PoolRegisterValueType::Unsigned16;
    // Threshold is expressed in decoded feedback units; running means strictly greater.
    float runningThreshold = 0;
    uint16_t runValue = 1;
    PoolRunModes modes{};
    // Mode held in its own register (FC03/FC06) instead of the run word. Each
    // mode then has its own setpoint, at setpoint/feedback address + mode value.
    bool separateMode = false;
    uint16_t modeRegister = 0;
    PoolTelemetryProfile telemetryProfile = PoolTelemetryProfile::None;
    uint32_t telemetryStaleMs = 30000;
    uint16_t stopValue = 0;
    uint16_t runningMask = 1;
    float rawPerUnit = 1;
    float rawOffset = 0;
    uint16_t rawStep = 1;
    PoolRawRounding rawRounding = PoolRawRounding::Nearest;
    float feedbackUnitsPerRaw = 1;
    float feedbackOffset = 0;
    uint32_t pollMs = 1000;
    uint32_t timeoutMs = 300;
    uint32_t staleMs = 5000;
    // Manufacturer startup period: commands are accepted, but RPM feedback lags.
    uint32_t startupFeedbackDelayMs = 0;
    uint8_t retries = 1;
};
struct PoolFlowPoint { float setpoint = 0; float litresPerHour = 0; };
struct PoolMqttConfig {
    char commandTopic[64]{}, stateTopic[64]{};
    char on[96] = "ON", off[96] = "OFF";
    char stateKey[32]{}, stateOn[32] = "ON", stateOff[32] = "OFF";
    uint32_t timeoutSec = 60;
};
inline bool poolRemoteControl(PoolControlKind kind) {
    return kind == PoolControlKind::Rs485 || kind == PoolControlKind::Mqtt;
}
inline bool poolBinaryControl(PoolControlKind kind) {
    return kind == PoolControlKind::Relay || kind == PoolControlKind::Mqtt;
}
struct PoolDriverConfig {
    PoolMqttConfig mqtt{};
    PoolDeviceCapabilities capabilities{};
    IoId outputs[POOL_MAX_SPEED_STEPS] = {IO_ID_INVALID, IO_ID_INVALID, IO_ID_INVALID, IO_ID_INVALID, IO_ID_INVALID, IO_ID_INVALID};
    uint32_t breakBeforeMakeMs = 250;
    float analogOff = 0;
    float analogGain = 0.1f;
    float analogOffset = 0;
    // Minimum applied/observed level required of each dependency. Zero disables level check.
    uint32_t verifiedFlowGraceMs = 0; // Opt-in for a heater with verified local protection.
    bool mirror = false;
    uint32_t dependencyOverrides = 0;
    uint32_t dependencyConfirmed = 0;
    float dependencyLevels[EquipmentValueSlots]{}; // indexed by bit of dependsOnMask
    float dependencyMinimum = 0;
    bool requireConfirmedDependency = false;
    uint8_t flowPointCount = 0;
    PoolFlowPoint flowPoints[POOL_MAX_SPEED_STEPS]{};
    PoolSerialConfig serial{};
};
/** Variable-speed pumps whose requested speed is owned by the persistent `requested_rpm` setting. */
inline bool poolPersistsRequestedSpeed(const PoolDriverConfig& c)
{
    return c.capabilities.unit == PoolSetpointUnit::Rpm ||
        (c.capabilities.kind == PoolControlKind::Rs485 && poolSerialInverPro(c.serial.model));
}
