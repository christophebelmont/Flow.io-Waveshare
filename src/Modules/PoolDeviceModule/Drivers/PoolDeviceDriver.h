#pragma once
#include <variant>
#include "Core/Services/IMqtt.h"
#include "Core/Services/PoolActuatorTypes.h"

/** All implementations are non-blocking and owned by the pool-device task. */
class IPoolDeviceDriver {
public:
    virtual ~IPoolDeviceDriver() = default;
    virtual bool begin(const PoolDriverConfig&, const IOServiceV2*, const ModbusMasterService*, uint8_t owner) = 0;
    virtual void applyTarget(const PoolDeviceTarget&, uint32_t revision) = 0;
    virtual void tick(uint32_t nowMs, bool writesEnabled) = 0;
    virtual const PoolDeviceFeedback& readState() const = 0;
};

class PoolDriverBase : public IPoolDeviceDriver {
public:
    bool begin(const PoolDriverConfig&, const IOServiceV2*, const ModbusMasterService*, uint8_t) override;
    void applyTarget(const PoolDeviceTarget&, uint32_t revision) override;
    const PoolDeviceFeedback& readState() const override { return state_; }
protected:
    void applied_(const PoolDeviceTarget&, uint32_t revision, uint32_t now);
    void failed_(uint16_t error, uint32_t now);
    bool writeDigital_(IoId, bool, uint32_t);
    bool writable_(bool enabled);
    bool outputsAvailable_(uint32_t now);
    PoolDriverConfig config_{};
    const IOServiceV2* io_ = nullptr;
    const ModbusMasterService* bus_ = nullptr;
    uint8_t owner_ = 0;
    PoolDeviceTarget target_{};
    uint32_t revision_ = 0;
    PoolDeviceFeedback state_{};
    uint32_t retryAt_ = 0;
};
class DigitalRelayDriver final : public PoolDriverBase {
public:
    bool begin(const PoolDriverConfig&, const IOServiceV2*, const ModbusMasterService*, uint8_t) override;
    void tick(uint32_t now, bool writesEnabled) override;
};
class DiscreteSpeedDriver final : public PoolDriverBase {
public:
    void tick(uint32_t now, bool writesEnabled) override;
private:
    bool cleared_ = false;
    uint32_t readyAt_ = 0;
};
class AnalogSetpointDriver final : public PoolDriverBase {
public:
    void tick(uint32_t now, bool writesEnabled) override;
};
class SerialDeviceDriver final : public PoolDriverBase {
public:
    bool begin(const PoolDriverConfig&, const IOServiceV2*, const ModbusMasterService*, uint8_t) override;
    void applyTarget(const PoolDeviceTarget&, uint32_t revision) override;
    void tick(uint32_t now, bool writesEnabled) override;
private:
    enum class Operation : uint8_t { None, Setpoint, Run, Status, Feedback, Telemetry, Limits, ModeWrite, ModeRead };
    bool submit_(Operation, uint32_t now);
    void consume_(const ModbusResponse&, uint32_t now);
    void commandAcknowledged_(uint32_t now);
    bool observedTargetReached_() const;
    void reconcileWrite_(uint32_t now);
    void finishReconnectRead_(bool moreReads, uint32_t now);
    void observeRunning_(uint32_t now);
    bool startupFeedbackPending_(uint32_t now) const;
    bool modeMatches_(uint16_t status, const PoolDeviceTarget& target) const;
    void linkFailure_(uint8_t result, uint32_t now);
    // After a read outage renew both critical observations before reconciling.
    Operation reconnectRead_ = Operation::None;
    Operation firstRead_() const;
    Operation uncertainWrite_ = Operation::None;
    static constexpr uint32_t DeliveryBudgetMs = 15000;
    // AquaGem accepts RS485 setpoints only after its power-on warmup.
    static constexpr uint32_t AquaGemPowerOnDelayMs = 60000;
    // AquaGem exposes measured speed only; do not require 1-RPM convergence
    // to acknowledge a command when the running state and write ACK match.
    static constexpr float AquaGemFeedbackToleranceRpm = 75.0f;
    bool runVerified_ = false;
    bool commandConfirmed_ = false;
    bool aquaGemFirstRead_ = false;
    uint32_t aquaGemWriteReadyAtMs_ = 0;
    bool runningObserved_ = false;
    uint32_t runningSinceMs_ = 0;
    uint32_t runningObservationAtMs_ = 0;
    uint8_t stopRepeats_ = 0;
    uint32_t stopRetryAt_ = 0;
    bool deliveryExpired_ = false;
    bool deliveryStarted_ = false;
    uint32_t deliveryAt_ = 0;
    uint16_t lastStatusWord_ = 0;
    bool modeKnown_(uint32_t now) const;
    uint16_t feedbackModeValue_() const;
    uint16_t lastModeValue_ = 0;
    uint32_t modeAt_ = 0;
    uint32_t modeRevision_ = 0;
    bool modeValid_ = false;
    bool modeFresh_ = false;
    uint16_t transaction_ = MODBUS_TRANSACTION_INVALID;
    Operation operation_ = Operation::None;
    Operation confirmation_ = Operation::None;
    PoolDeviceTarget sentTarget_{};
    uint32_t sentRevision_ = 0;
    uint32_t speedRevision_ = 0;
    bool stopAcknowledged_ = false;
    uint8_t communicationFailures_ = 0;
    bool recoveryRound_ = false;
    uint32_t lastCommunicationAtMs_ = 0;
    bool communicationResponseSeen_ = false;
    bool communicationMonitoringStarted_ = false;
    uint32_t nextRequestAt_ = 0;
    uint32_t limitRevision_ = 0;
    bool limitValid_ = false;
    float maximumTemperature_ = 0;
    uint32_t nextPollAt_ = 0;
    uint32_t statusAt_ = 0;
    uint32_t levelAt_ = 0;
    bool statusValid_ = false;
    bool levelValid_ = false;
    bool pollLevel_ = false;
    bool frozen_ = false;
    bool pollTelemetry_ = false;
    uint8_t telemetryBlock_ = 0;
    PoolTelemetryMap telemetryMap_{};
};

// Every callback and tick is serialized by PoolDeviceModule's state mutex.
// Queue entries identify a slot, never a cached ON command.
class MqttDeviceDriver final : public PoolDriverBase {
public:
    static constexpr uint8_t ProducerId = 55;
    void attach(const MqttService* service) { mqtt_ = service; }
    bool begin(const PoolDriverConfig&, const IOServiceV2*, const ModbusMasterService*, uint8_t) override;
    void tick(uint32_t now, bool enabled) override;
    MqttBuildResult build(MqttBuildContext& out, uint32_t now);
    void published();
    void updateSettings(const PoolMqttConfig& settings) { config_.mqtt = settings; }
    void requestStop() { passive_ = false; }
    void waitForFirstRequest() { passive_ = true; }
    bool observe(bool running, uint32_t receivedMs, uint32_t now, bool allowExternal = false);
private:
    const MqttService* mqtt_ = nullptr;
    uint32_t pendingRevision_ = 0, pendingAt_ = 0, lastQueue_ = 0;
    uint32_t builtRevision_ = 0, builtAt_ = 0, sentRevision_ = 0, sentAt_ = 0;
    bool passive_ = false;
    bool enabled_ = false, queued_ = false;
};
class PoolDeviceDriver {
public:
    IPoolDeviceDriver& configure(PoolControlKind kind);
    IPoolDeviceDriver& get();
    MqttDeviceDriver* mqtt() { return std::get_if<MqttDeviceDriver>(&driver_); }
private:
    std::variant<DigitalRelayDriver, DiscreteSpeedDriver, AnalogSetpointDriver, SerialDeviceDriver, MqttDeviceDriver> driver_{};
};

bool validatePoolDriverConfig(const PoolDriverConfig& config);
bool validatePoolTarget(const PoolDriverConfig&, const PoolDeviceTarget&);
/** Quantize the wire value within the configured running range (never the stop code). */
uint16_t poolSerialRawSetpoint(const PoolDriverConfig&, float setpoint);

float poolCalibratedFlow(const PoolDriverConfig&, float setpoint);
