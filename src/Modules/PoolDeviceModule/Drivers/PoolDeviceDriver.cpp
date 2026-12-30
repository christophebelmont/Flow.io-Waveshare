#include "PoolDeviceDriver.h"
#include "Modules/IOModule/IOProtocols/Modbus/ModbusRtuCodec.h"
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::PoolDeviceModule)
#include "Core/ModuleLog.h"
#include <Arduino.h>
#include <cmath>
#include <cstring>

namespace {
bool transientModbusException(uint8_t code)
{
    // Acknowledge (processing), busy, gateway unavailable, or target silent.
    return code == 0x05 || code == 0x06 || code == 0x0A || code == 0x0B;
}
bool due(uint32_t now, uint32_t deadline) { return deadline == 0 || int32_t(now - deadline) >= 0; }
double firstRawStep(const PoolDriverConfig& c)
{
    return std::ceil((double(c.capabilities.minimum) * c.serial.rawPerUnit + c.serial.rawOffset) / c.serial.rawStep);
}
double lastRawStep(const PoolDriverConfig& c)
{
    return std::floor((double(c.capabilities.maximum) * c.serial.rawPerUnit + c.serial.rawOffset) / c.serial.rawStep);
}
}

uint16_t poolSerialRawSetpoint(const PoolDriverConfig& c, float setpoint)
{
    const auto& s = c.serial;
    const double steps = (double(setpoint) * s.rawPerUnit + s.rawOffset) / s.rawStep;
    double quantized = s.rawRounding == PoolRawRounding::Down ? std::floor(steps) : std::round(steps);
    quantized = std::fmax(firstRawStep(c), std::fmin(lastRawStep(c), quantized));
    return uint16_t(quantized * s.rawStep);
}

bool validatePoolTarget(const PoolDriverConfig& c, const PoolDeviceTarget& t)
{
    if (!std::isfinite(t.setpoint) || c.capabilities.stepCount > POOL_MAX_SPEED_STEPS) return false;
    const auto& caps = c.capabilities;
    if (caps.kind == PoolControlKind::Rs485 && c.serial.modes.count) {
        if (c.serial.modes.count > POOL_MAX_RUN_MODES || t.mode >= c.serial.modes.count) return false;
    } else if (t.mode != 0) return false;
    if (poolBinaryControl(caps.kind)) return t.setpoint == caps.startup;
    if (t.setpoint < caps.minimum || t.setpoint > caps.maximum) return false;
    if (caps.kind == PoolControlKind::Discrete) {
        for (uint8_t i = 0; i < caps.stepCount; ++i) if (t.setpoint == caps.steps[i]) return true;
        return false;
    }
    return true;
}

bool validatePoolDriverConfig(const PoolDriverConfig& c)
{
    if (c.flowPointCount > POOL_MAX_SPEED_STEPS) return false;
    for (uint8_t i = 0; i < c.flowPointCount; ++i) {
        const auto& point = c.flowPoints[i];
        if (!std::isfinite(point.setpoint) || !std::isfinite(point.litresPerHour) || point.litresPerHour < 0 ||
            (i && point.setpoint <= c.flowPoints[i-1].setpoint)) return false;
    }
    const auto& p = c.capabilities;
    if (uint8_t(p.kind) > uint8_t(PoolControlKind::Mqtt) || uint8_t(p.unit) > uint8_t(PoolSetpointUnit::Rpm) || !std::isfinite(p.minimum) ||
        !std::isfinite(p.maximum) || p.minimum > p.maximum ||
        !std::isfinite(c.dependencyMinimum) || c.breakBeforeMakeMs > 60000 ||
        !validatePoolTarget(c, {true, p.startup})) return false;
    if ((p.unit == PoolSetpointUnit::SpeedPercent || p.unit == PoolSetpointUnit::PowerPercent) &&
        (p.minimum < 0 || p.maximum > 100)) return false;
    if (p.unit == PoolSetpointUnit::Rpm && (p.minimum < 0 || p.maximum > 65535)) return false;
    const uint8_t count = p.kind == PoolControlKind::Discrete ? p.stepCount : 1;
    if (c.mirror && p.kind == PoolControlKind::Relay) return false;
    if (p.kind == PoolControlKind::Mqtt) {
        const auto& m = c.mqtt;
        const auto topicValid = [](const char* topic) {
            return topic[0] && topic[0] != '$' && !std::strpbrk(topic, "#+\r\n");
        };
        return !c.verifiedFlowGraceMs && topicValid(m.commandTopic) && topicValid(m.stateTopic) &&
            std::strcmp(m.commandTopic, m.stateTopic) && m.on[0] && m.off[0] && std::strcmp(m.on, m.off) &&
            m.stateOn[0] && m.stateOff[0] && std::strcmp(m.stateOn, m.stateOff) &&
            m.timeoutSec >= 1 && m.timeoutSec <= 86400;
    }
    if (p.kind != PoolControlKind::Rs485) {
        if (!count || count > POOL_MAX_SPEED_STEPS) return false;
        for (uint8_t i = 0; i < count; ++i) {
            if (c.outputs[i] == IO_ID_INVALID) return false;
            for (uint8_t j = 0; j < i; ++j) if (c.outputs[j] == c.outputs[i]) return false;
            if (p.kind == PoolControlKind::Discrete &&
                (!std::isfinite(p.steps[i]) || p.steps[i] < p.minimum || p.steps[i] > p.maximum ||
                 (i && p.steps[i] <= p.steps[i-1]))) return false;
        }
    }
    if (c.verifiedFlowGraceMs && (p.kind != PoolControlKind::Rs485 ||
        c.serial.model != PoolSerialModel::Polytropic || c.verifiedFlowGraceMs > 60000)) return false;
    if (p.kind == PoolControlKind::Analog)
        return std::isfinite(c.analogGain) && c.analogGain != 0 &&
            std::isfinite(c.analogOffset) && std::isfinite(c.analogOff) &&
            std::isfinite(p.minimum * c.analogGain + c.analogOffset) &&
            std::isfinite(p.maximum * c.analogGain + c.analogOffset);
    if (p.kind != PoolControlKind::Rs485) return true;
    const auto& s = c.serial;
    if (uint8_t(s.model) > uint8_t(PoolSerialModel::Fairland)) return false;
    if (s.runningSource == PoolRunningSource::DeviceStatus && s.protocol != RegisterWireProtocol::AquaGem &&
        !poolSerialInverPro(s.model)) return false;
    const bool telemetry = s.telemetryProfile != PoolTelemetryProfile::None;
    if (uint8_t(s.telemetryProfile) > uint8_t(PoolTelemetryProfile::Fairland) ||
        (telemetry && (s.protocol != RegisterWireProtocol::ModbusRtu ||
                      s.telemetryStaleMs > 600000 ||
                      uint64_t(s.telemetryStaleMs) < uint64_t(poolSerialSeparateModeHeatPump(s.model) ? 2 * POOL_TELEMETRY_BLOCKS : 4) * s.pollMs + s.timeoutMs))) return false;
    if (s.modes.count > POOL_MAX_RUN_MODES ||
        (s.modes.count && s.control != PoolSerialControl::SeparateRun)) return false;
    for (uint8_t i = 0; i < s.modes.count; ++i) {
        const auto& mode = s.modes.options[i];
        if (!mode.label[0] || !std::memchr(mode.label, '\0', sizeof(mode.label)) ||
            (!s.separateMode && mode.value == s.stopValue)) return false;
        for (uint8_t j = 0; j < i; ++j) {
            if (mode.value == s.modes.options[j].value || std::strcmp(mode.label, s.modes.options[j].label) == 0) return false;
        }
    }
    if (!std::isfinite(s.rawPerUnit) || s.rawPerUnit <= 0 || !std::isfinite(s.rawOffset) ||
        !std::isfinite(s.feedbackUnitsPerRaw) || s.feedbackUnitsPerRaw <= 0 ||
        !std::isfinite(s.feedbackOffset) || !std::isfinite(65535.0f * s.feedbackUnitsPerRaw + s.feedbackOffset) ||
        !std::isfinite(-32768.0f * s.feedbackUnitsPerRaw + s.feedbackOffset) ||
        uint8_t(s.control) > uint8_t(PoolSerialControl::SetpointOrStop) ||
        uint8_t(s.runningSource) > uint8_t(PoolRunningSource::DeviceStatus) ||
        uint8_t(s.feedbackType) > uint8_t(PoolRegisterValueType::Signed16) ||
        uint8_t(s.rawRounding) > uint8_t(PoolRawRounding::Down) || !s.rawStep ||
        !std::isfinite(s.runningThreshold) ||
        (s.control == PoolSerialControl::SeparateRun && !s.modes.count && s.runValue == s.stopValue) ||
        (s.hasFeedback && s.runningSource == PoolRunningSource::StatusMask && !s.runningMask) ||
        s.line.busId != 0 || s.line.baud < 1200 || s.line.baud > 115200 || s.line.parity > 2 ||
        (s.line.stopBits != 1 && s.line.stopBits != 2) || s.line.quietMs > 1000 ||
        s.line.lateResponseGuardMs > 5000 || s.timeoutMs < 10 || s.timeoutMs > 5000 || s.retries > 3 ||
        s.pollMs < 50 || s.pollMs > 60000 || s.staleMs < (telemetry ? 4 : 2) * s.pollMs + s.timeoutMs || s.staleMs > 300000)
        return false;
    if (double(p.minimum) * s.rawPerUnit + s.rawOffset < 0 ||
        double(p.maximum) * s.rawPerUnit + s.rawOffset > 65535 ||
        firstRawStep(c) > lastRawStep(c)) return false;
    if (s.control == PoolSerialControl::SetpointOrStop && s.stopValue % s.rawStep == 0 &&
        s.stopValue >= firstRawStep(c) * s.rawStep && s.stopValue <= lastRawStep(c) * s.rawStep) return false;
    const PoolRegisterOperation operations[] = {s.run, s.setpoint, s.status, s.feedback};
    for (uint8_t i = 0; i < (s.hasFeedback ? 4 : 2); ++i) {
        if ((i == 0 && s.control == PoolSerialControl::SetpointOrStop) ||
            (i == 2 && s.runningSource != PoolRunningSource::StatusMask)) continue;
        ModbusRequest r{};
        r.slaveAddress = s.address; r.protocol = s.protocol;
        r.function = operations[i].function; r.operation = operations[i].operation;
        r.registerAddress = operations[i].address;
        if (i < 2) r.values[0] = s.stopValue;
        r.responseLayout = operations[i].responseLayout;
        if (!ModbusRtuCodec::validRequest(r) ||
            (i < 2 ? ModbusRtuCodec::operation(r) == RegisterOperation::Read :
                     ModbusRtuCodec::operation(r) != RegisterOperation::Read)) return false;
    }
    return true;
}

bool PoolDriverBase::begin(const PoolDriverConfig& config, const IOServiceV2* io,
                           const ModbusMasterService* bus, uint8_t owner)
{
    if (!owner || !validatePoolDriverConfig(config)) return false;
    config_ = config; io_ = io; bus_ = bus; owner_ = owner;
    target_ = {false, config.capabilities.startup};
    if (config.capabilities.kind == PoolControlKind::Rs485) {
        state_.communicationLost = false;
        state_.communicationDegraded = false;
        state_.communicationFresh = false;
        state_.hasObservation = false;
        state_.observedValid = false;
        state_.quality = PoolFeedbackQuality::Unknown;
    }
    return config.capabilities.kind == PoolControlKind::Rs485 ?
        bus && bus->submit && bus->poll && bus->cancelOwner :
        io && io->runtimeStatus && io->readDigital && io->readValue && io->writeDigital && io->writeAnalog;
}

bool SerialDeviceDriver::begin(const PoolDriverConfig& config, const IOServiceV2* io,
                               const ModbusMasterService* bus, uint8_t owner)
{
    if (!PoolDriverBase::begin(config, io, bus, owner)) return false;
    state_.communicationLost = false;
    state_.communicationDegraded = false;
    state_.communicationFresh = false;
    state_.hasObservation = false;
    state_.observedValid = false;
    state_.quality = PoolFeedbackQuality::Unknown;
    state_.changedAtMs = millis();
    lastCommunicationAtMs_ = state_.changedAtMs;
    communicationResponseSeen_ = false;
    communicationMonitoringStarted_ = false;
    aquaGemFirstRead_ = false;
    aquaGemWriteReadyAtMs_ = 0;
    commandConfirmed_ = false;
    telemetryMap_ = poolTelemetryMap(config_.serial.telemetryProfile);
    telemetryBlock_ = telemetryMap_.firstPolledBlock;
    return true;
}

void PoolDriverBase::applyTarget(const PoolDeviceTarget& t, uint32_t revision)
{
    if (revision_ == revision) return;
    target_ = t; revision_ = revision;
    state_.phase = PoolCommandPhase::Pending;
    retryAt_ = 0;
}

bool PoolDriverBase::writable_(bool enabled)
{
    if (!enabled) { state_.phase = PoolCommandPhase::Frozen; return false; }
    return true;
}

bool PoolDriverBase::outputsAvailable_(uint32_t now)
{
    const uint8_t count = config_.capabilities.kind == PoolControlKind::Discrete ?
        config_.capabilities.stepCount : 1;
    for (uint8_t i = 0; i < count; ++i) {
        IoRuntimeStatus runtime{};
        const IoStatus result = io_->runtimeStatus(io_->ctx, config_.outputs[i], &runtime);
        if (result == IO_OK && runtime.state == IO_RUNTIME_ACTIVE) continue;
        const IoStatus error = result != IO_OK ? result :
            (runtime.state == IO_RUNTIME_MANUALLY_DISABLED ? IO_ERR_DISABLED : IO_ERR_NOT_READY);
        state_.appliedValid = false;
        failed_(error, now);
        return false;
    }
    return true;
}

void PoolDriverBase::applied_(const PoolDeviceTarget& t, uint32_t revision, uint32_t now)
{
    state_.applied = t;
    state_.appliedValid = true;
    state_.appliedRevision = revision;
    state_.online = true;
    state_.phase = revision == revision_ ? PoolCommandPhase::Applied : PoolCommandPhase::Pending;
    state_.error = 0;
    state_.changedAtMs = now;
    // A physical output or acknowledgement is evidence of the command, not of rotation.
    if (!config_.serial.hasFeedback || config_.capabilities.kind != PoolControlKind::Rs485) {
        state_.observed = t;
        state_.observedValid = true;
        state_.quality = PoolFeedbackQuality::Estimated;
        state_.observedAtMs = now;
    }
}
void PoolDriverBase::failed_(uint16_t error, uint32_t now)
{
    state_.communicationDegraded = false;
    state_.error = error; state_.phase = PoolCommandPhase::Failed;
    state_.appliedValid = false;
    state_.online = false; state_.observedValid = false;
    state_.quality = PoolFeedbackQuality::Unknown; state_.changedAtMs = now;
    retryAt_ = now + 1000;
}
bool PoolDriverBase::writeDigital_(IoId id, bool on, uint32_t now)
{
    return io_->writeDigital(io_->ctx, id, on, now, owner_) == IO_OK;
}
bool DigitalRelayDriver::begin(const PoolDriverConfig& config, const IOServiceV2* io,
                               const ModbusMasterService* bus, uint8_t owner)
{
    if (!PoolDriverBase::begin(config, io, bus, owner)) return false;
    // IO has already applied its boot policy (initial value or retained latch).
    // Observe it without writing so the controller can adopt that state.
    tick(millis(), false);
    return true;
}

void DigitalRelayDriver::tick(uint32_t now, bool enabled)
{
    if (!outputsAvailable_(now)) return;
    uint8_t on = 0;
    const IoStatus read = io_->readDigital(io_->ctx, config_.outputs[0], &on, nullptr, nullptr);
    if (read == IO_OK) {
        if (!state_.observedValid || state_.observed.running != (on != 0)) state_.changedAtMs = now;
        state_.observed = {on != 0, config_.capabilities.startup};
        state_.observedValid = true;
        state_.observedAtMs = now;
        state_.quality = PoolFeedbackQuality::Estimated;
        state_.online = true;
        state_.error = 0;
    } else {
        state_.observedValid = false;
        state_.quality = PoolFeedbackQuality::Unknown;
        // A missing readback must not prevent an explicit stop from being sent.
        if (!enabled) failed_(read, now);
    }
    if (!writable_(enabled) || !due(now, retryAt_)) return;
    if (state_.observedValid && state_.observed.running == target_.running) {
        if (!state_.appliedValid || state_.appliedRevision != revision_) applied_(target_, revision_, now);
        else state_.phase = PoolCommandPhase::Applied;
        return;
    }
    if (writeDigital_(config_.outputs[0], target_.running, now)) applied_(target_, revision_, now);
    else failed_(IO_ERR_HW, now);
}
void DiscreteSpeedDriver::tick(uint32_t now, bool enabled)
{
    if (!outputsAvailable_(now)) { cleared_ = false; return; }
    if (!writable_(enabled) || !due(now, retryAt_)) return;
    if (!cleared_ && state_.appliedValid && state_.appliedRevision == revision_) {
        bool matches = true;
        for (uint8_t i = 0; i < config_.capabilities.stepCount; ++i) {
            uint8_t on = 0;
            const IoStatus result = io_->readDigital(io_->ctx, config_.outputs[i], &on, nullptr, nullptr);
            if (result != IO_OK) { failed_(result, now); return; }
            const bool expected = target_.running && target_.setpoint == config_.capabilities.steps[i];
            matches = matches && ((on != 0) == expected);
        }
        if (matches) { state_.phase = PoolCommandPhase::Applied; return; }
        // Any output mismatch requires a new all-off interval before energising a speed.
        cleared_ = false;
    }
    if (!cleared_) {
        bool ok = true;
        for (uint8_t i = 0; i < config_.capabilities.stepCount; ++i)
            if (!writeDigital_(config_.outputs[i], false, now)) ok = false;
        if (!ok) { failed_(IO_ERR_HW, now); return; }
        state_.applied = {false, target_.setpoint}; state_.appliedValid = true;
        state_.observed = state_.applied; state_.observedValid = true;
        state_.quality = PoolFeedbackQuality::Estimated;
        state_.observedAtMs = now; state_.changedAtMs = now;
        cleared_ = true; readyAt_ = now + config_.breakBeforeMakeMs;
    }
    if (!target_.running) { applied_(target_, revision_, now); cleared_ = false; return; }
    if (!due(now, readyAt_)) return;
    for (uint8_t i = 0; i < config_.capabilities.stepCount; ++i) {
        if (target_.setpoint != config_.capabilities.steps[i]) continue;
        if (writeDigital_(config_.outputs[i], true, now)) applied_(target_, revision_, now);
        else failed_(IO_ERR_HW, now);
        cleared_ = false;
        return;
    }
    failed_(IO_ERR_INVALID_ARG, now);
}
void AnalogSetpointDriver::tick(uint32_t now, bool enabled)
{
    if (!outputsAvailable_(now)) return;
    if (!writable_(enabled) || !due(now, retryAt_)) return;
    const float value = target_.running ? target_.setpoint * config_.analogGain + config_.analogOffset : config_.analogOff;
    if (state_.appliedValid && state_.appliedRevision == revision_) {
        IoValue current{};
        if (io_->readValue(io_->ctx, config_.outputs[0], &current) == IO_OK &&
            current.valid && current.type == IO_VAL_FLOAT && current.v.f == value) {
            state_.phase = PoolCommandPhase::Applied; return;
        }
    }
    const IoStatus result = io_->writeAnalog(io_->ctx, config_.outputs[0], value, now, owner_);
    if (result == IO_OK) applied_(target_, revision_, now);
    else failed_(result, now);
}

void SerialDeviceDriver::applyTarget(const PoolDeviceTarget& t, uint32_t revision)
{
    if (revision == revision_) return;
    LOGI("RS485 command rev=%lu at_ms=%lu requested_run=%u requested_value=%.2f previous_observed_run=%u previous_observed_value=%.2f previous_valid=%u comm_degraded=%u comm_lost=%u",
         (unsigned long)revision, (unsigned long)millis(), t.running ? 1U : 0U, (double)t.setpoint,
         state_.observed.running ? 1U : 0U, (double)state_.observed.setpoint,
         state_.observedValid ? 1U : 0U, state_.communicationDegraded ? 1U : 0U,
         state_.communicationLost ? 1U : 0U);
    uncertainWrite_ = Operation::None;
    reconnectRead_ = t.running && state_.communicationDegraded && config_.serial.hasFeedback
        ? firstRead_() : Operation::None;
    runVerified_ = false;
    commandConfirmed_ = false;
    stopRepeats_ = 0;
    stopRetryAt_ = 0;
    deliveryExpired_ = false;
    deliveryStarted_ = false;
    stopAcknowledged_ = false;
    confirmation_ = Operation::None;
    recoveryRound_ = false;
    // Drop queued obsolete operations. The arbiter drains any active exchange before proceeding.
    if (transaction_ != MODBUS_TRANSACTION_INVALID) {
        bus_->cancelOwner(bus_->ctx, owner_);
        transaction_ = MODBUS_TRANSACTION_INVALID;
        operation_ = Operation::None;
    }
    PoolDriverBase::applyTarget(t, revision);
}

bool SerialDeviceDriver::submit_(Operation op, uint32_t now)
{
    const auto& c = config_.serial;
    const PoolRegisterOperation* wire = nullptr;
    if (op == Operation::Telemetry && !telemetryMap_.polled()) return false;
    const PoolTelemetryBlock telemetryBlock = op == Operation::Telemetry ?
        telemetryMap_.blocks[telemetryBlock_] : PoolTelemetryBlock{};
    const PoolRegisterOperation telemetryRead{
        telemetryBlock.address, telemetryBlock.function ? telemetryBlock.function : telemetryMap_.function,
        RegisterOperation::Read};
    const bool statusRead = op == Operation::Status;
    // The mode has its own register: read it just before every status read.
    if (statusRead && c.separateMode && !modeFresh_) op = Operation::ModeRead;
    const PoolRegisterOperation modeWrite{c.modeRegister, MODBUS_FC_WRITE_SINGLE_REGISTER, RegisterOperation::WriteSingle};
    const PoolRegisterOperation modeRead{c.modeRegister, MODBUS_FC_READ_HOLDING_REGISTERS, RegisterOperation::Read};
    const PoolRegisterOperation limitRead{58, MODBUS_FC_READ_HOLDING_REGISTERS, RegisterOperation::Read};
    switch (op) {
        case Operation::Setpoint: wire = &c.setpoint; break;
        case Operation::Run: wire = c.control == PoolSerialControl::SetpointOrStop ? &c.setpoint : &c.run; break;
        case Operation::Status: wire = &c.status; break;
        case Operation::Feedback: wire = &c.feedback; break;
        case Operation::Telemetry: wire = &telemetryRead; break;
        case Operation::Limits: wire = &limitRead; break;
        case Operation::ModeWrite: wire = &modeWrite; break;
        case Operation::ModeRead: wire = &modeRead; break;
        default: return false;
    }
    ModbusRequest r{};
    r.ownerId = owner_; r.slaveAddress = c.address; r.line = c.line; r.protocol = c.protocol;
    r.function = wire->function; r.operation = wire->operation; r.registerAddress = wire->address;
    r.responseLayout = wire->responseLayout;
    if (c.separateMode) {
        if (op == Operation::Setpoint) r.registerAddress += c.modes.options[target_.mode].value;
        if (op == Operation::Feedback) r.registerAddress += feedbackModeValue_();
    }
    if (op == Operation::Telemetry)
        r.registerCount = r.function == MODBUS_FC_READ_DISCRETE_INPUTS ? telemetryBlock.count * 16U : telemetryBlock.count;
    else if (op == Operation::Feedback && poolSerialInverPro(c.model)) r.registerCount = kInverProBlocks[0].count;
    r.responseTimeoutMs = c.timeoutMs;
    r.retries = wire->operation == RegisterOperation::Read || !c.hasFeedback ? c.retries : 0;
    r.transactionBudgetMs = 3000U + c.timeoutMs * (1U + r.retries) + c.line.lateResponseGuardMs * r.retries;
    if (target_.running && deliveryStarted_ && !deliveryExpired_ &&
        (!state_.appliedValid || state_.appliedRevision != revision_)) {
        const auto remaining = DeliveryBudgetMs - (now - deliveryAt_);
        if (remaining < r.transactionBudgetMs) r.transactionBudgetMs = remaining;
    }
    // A fresh stop is always safety priority.
    // Later recovery rounds must yield to new commands and their confirmations.
    r.priority = recoveryRound_ ? MODBUS_PRIORITY_NORMAL :
        op == Operation::Run && !target_.running ? MODBUS_PRIORITY_SAFETY :
        (op == Operation::Run || op == Operation::Setpoint || op == Operation::Limits ||
         op == Operation::ModeWrite || op == confirmation_ || (statusRead && confirmation_ == Operation::Status) ? MODBUS_PRIORITY_COMMAND : MODBUS_PRIORITY_BACKGROUND);
    if (op == Operation::Run) {
        if (!target_.running) r.values[0] = c.stopValue;
        else if (c.control == PoolSerialControl::SetpointOrStop) r.values[0] = poolSerialRawSetpoint(config_, target_.setpoint);
        else if (c.modes.count && !c.separateMode) r.values[0] = c.modes.options[target_.mode].value;
        else r.values[0] = c.runValue;
    }
    if (op == Operation::Setpoint) r.values[0] = poolSerialRawSetpoint(config_, target_.setpoint);
    if (op == Operation::ModeWrite) r.values[0] = c.modes.options[target_.mode].value;
    const auto result = bus_->submit(bus_->ctx, &r, &transaction_);
    if (result != MODBUS_RESULT_OK) {
        transaction_ = MODBUS_TRANSACTION_INVALID;
        if (result == MODBUS_RESULT_INVALID_ARGUMENT) failed_(result, now);
        else linkFailure_(result, now);
        return false;
    }
    nextRequestAt_ = now + c.line.minimumRequestIntervalMs;
    if (op == Operation::Status) modeFresh_ = false;
    operation_ = op; sentTarget_ = target_; sentRevision_ = revision_;
    if (sentTarget_.running || op == Operation::Setpoint || uncertainWrite_ == Operation::Setpoint) {
        sentTarget_.setpoint = (poolSerialRawSetpoint(config_, target_.setpoint) - c.rawOffset) / c.rawPerUnit;
    }
    LOGD("RS485 command rev=%lu tx=%u op=%u register=%u value=%u submitted_at_ms=%lu",
         (unsigned long)revision_, transaction_, (unsigned)op, r.registerAddress,
         (unsigned)r.values[0], (unsigned long)now);
    return true;
}
void SerialDeviceDriver::commandAcknowledged_(uint32_t now)
{
    applied_(sentTarget_, sentRevision_, now);
    nextPollAt_ = now;
    runVerified_ = !config_.serial.hasFeedback;
    if (!sentTarget_.running && config_.serial.hasFeedback) {
        stopRetryAt_ = now + (1000U << stopRepeats_);
    }
    if (config_.serial.hasFeedback) {
        confirmation_ = firstRead_();
        state_.phase = PoolCommandPhase::Confirming;
    }
}

void SerialDeviceDriver::linkFailure_(uint8_t result, uint32_t now)
{
    state_.communicationDegraded = true;
    state_.error = result;
    state_.changedAtMs = now;
    // Logged once per outage: a device left switched off would otherwise
    // repeat it every retry. "RS485 communication fresh" marks the recovery.
    const bool firstFailure = communicationFailures_ == 0;
    if (communicationFailures_ < 4) ++communicationFailures_;
    recoveryRound_ = true;
    retryAt_ = now + (1000U << (communicationFailures_ - 1U));
    if (firstFailure) {
        LOGW("RS485 communication failure rev=%lu tx=%u result=%u retry_in_ms=%lu observed_age_ms=%lu",
             (unsigned long)revision_, transaction_, result,
             (unsigned long)(retryAt_ - now),
             (unsigned long)(state_.hasObservation ? now - state_.observedAtMs : UINT32_MAX));
    }
}

SerialDeviceDriver::Operation SerialDeviceDriver::firstRead_() const
{
    return config_.serial.runningSource == PoolRunningSource::StatusMask ? Operation::Status : Operation::Feedback;
}

bool SerialDeviceDriver::modeKnown_(uint32_t now) const
{
    return modeValid_ && uint32_t(now - modeAt_) <= config_.serial.staleMs;
}

uint16_t SerialDeviceDriver::feedbackModeValue_() const
{
    const auto& modes = config_.serial.modes;
    // Verifying a lost setpoint write concerns the requested mode's register;
    // otherwise follow the mode the heat pump is actually in.
    if (modeValid_ && uncertainWrite_ != Operation::Setpoint)
        for (uint8_t i = 0; i < modes.count; ++i)
            if (modes.options[i].value == lastModeValue_) return lastModeValue_;
    return modes.options[target_.mode].value;
}

bool SerialDeviceDriver::modeMatches_(uint16_t status, const PoolDeviceTarget& target) const
{
    if (config_.serial.separateMode)
        return !target.running || (modeValid_ && lastModeValue_ == config_.serial.modes.options[target.mode].value);
    if (config_.serial.model != PoolSerialModel::Polytropic || !target.running) return true;
    return (status & 0x0FU) == (config_.serial.modes.options[target.mode].value & 0x0FU);
}

bool SerialDeviceDriver::observedTargetReached_() const
{
    if (!state_.observedValid || state_.observed.running != state_.applied.running) return false;
    if (!modeMatches_(lastStatusWord_, state_.applied)) return false;
    const auto& serial = config_.serial;
    // A combined stop register reports a stopped speed, not the prepared target.
    if (!state_.applied.running && serial.control == PoolSerialControl::SetpointOrStop) return true;
    // The register read back belongs to the current mode, which a stop does not change.
    if (!state_.applied.running && serial.separateMode) return true;
    // InverPro: the write is acknowledged and the status bit confirms rotation.
    // The measured capacity legitimately differs for up to 25 minutes while the
    // pump primes itself (up to 120 %), or when it limits its own speed.
    if (poolSerialInverPro(serial.model)) return true;
    // Same for Speck and Emaux: priming runs at its own speed (several minutes by
    // default) and the feedback is the measured speed, not a copy of the request.
    if (poolSerialRpmPump(serial.model)) return true;
    // Compare with the normalized wire target, within the feedback register's
    // resolution. An acknowledgement or an old startup RPM is not convergence.
    // AquaGem reports the physical RPM, not a separate register containing
    // the requested speed. Small deviations (e.g. 1650 measured for a 1670
    // request) must not create a false command timeout after an acknowledged
    // write. Keep exact wire-resolution matching for other devices.
    const double tolerance = serial.model == PoolSerialModel::AquaGem
        ? double(AquaGemFeedbackToleranceRpm)
        : double(serial.feedbackUnitsPerRaw) * 0.5;
    return std::fabs(double(state_.observed.setpoint) - state_.applied.setpoint) <= tolerance;
}

void SerialDeviceDriver::reconcileWrite_(uint32_t now)
{
    // Only this revision can reach here: applyTarget cancels obsolete probes.
    const auto write = uncertainWrite_;
    uncertainWrite_ = Operation::None;
    const bool speedMatches = std::fabs(state_.observed.setpoint - sentTarget_.setpoint) <=
        config_.serial.feedbackUnitsPerRaw * 0.5f;
    if (write == Operation::Setpoint && speedMatches) {
        speedRevision_ = revision_;
        if (!target_.running) commandAcknowledged_(now);
    } else if (write == Operation::Run && state_.observed.running == target_.running &&
               modeMatches_(lastStatusWord_, target_)) {
        if (target_.running && config_.serial.control == PoolSerialControl::SetpointOrStop && !speedMatches) {
            // An ACK may have been lost while the pump accepted the command.
            // Confirm ON independently, and wait for startup feedback before
            // deciding whether the current speed command needs another write.
            runVerified_ = true;
            if (startupFeedbackPending_(now)) uncertainWrite_ = write;
            state_.changedAtMs = now;
            return;
        }
        if (!target_.running && config_.serial.control == PoolSerialControl::SeparateRun)
            stopAcknowledged_ = true;
        else {
            commandAcknowledged_(now);
            // This recovery is based on a physical read, not a wire ACK.
            runVerified_ = true;
        }
    }
    // A mismatch leaves this write pending; only the current target is eligible.
    state_.changedAtMs = now;
}

void SerialDeviceDriver::finishReconnectRead_(bool moreReads, uint32_t now)
{
    (void)now;
    // Reconnecting never authorizes replay of a stale Flow.io target. The
    // physical state will be adopted by PoolDevice after a complete readback.
    reconnectRead_ = moreReads ? Operation::Feedback : Operation::None;
}

void SerialDeviceDriver::observeRunning_(uint32_t now)
{
    if (state_.observed.running && (!runningObserved_ ||
        uint32_t(now - runningObservationAtMs_) > config_.serial.staleMs)) runningSinceMs_ = now;
    runningObserved_ = state_.observed.running;
    runningObservationAtMs_ = now;
}

bool SerialDeviceDriver::startupFeedbackPending_(uint32_t now) const
{
    return runningObserved_ && uint32_t(now - runningSinceMs_) < config_.serial.startupFeedbackDelayMs;
}

void SerialDeviceDriver::consume_(const ModbusResponse& r, uint32_t now)
{
    LOGD("RS485 response rev=%lu tx=%u op=%u result=%u at_ms=%lu valid=%u rpm=%u status=%u",
         (unsigned long)sentRevision_, r.transactionId, (unsigned)operation_, r.result,
         (unsigned long)now, r.aquaGem.valid ? 1U : 0U,
         (unsigned)r.aquaGem.rpm, (unsigned)r.aquaGem.status);
    if (operation_ == Operation::Telemetry) {
        auto& t = state_.telemetry;
        const auto& block = telemetryMap_.blocks[telemetryBlock_];
        t.error = r.result;
        if (r.result == MODBUS_RESULT_OK && r.registerCount == block.count) {
            for (uint8_t i = 0; i < block.count; ++i) t.raw[block.offset + i] = r.values[i];
            t.readAtMs[telemetryBlock_] = now;
            t.validBlocks |= uint8_t(1U << telemetryBlock_);
        } else {
            t.validBlocks &= uint8_t(~(1U << telemetryBlock_));
            if (r.result == MODBUS_RESULT_OK) t.error = MODBUS_RESULT_PROTOCOL_ERROR;
        }
        if (++telemetryBlock_ >= telemetryMap_.blockCount) telemetryBlock_ = telemetryMap_.firstPolledBlock;
        state_.changedAtMs = now;
        return;
    }
    if (r.result != MODBUS_RESULT_OK) {
        if ((r.result == MODBUS_RESULT_EXCEPTION && !transientModbusException(r.exceptionCode)) ||
            r.result == MODBUS_RESULT_INVALID_ARGUMENT) {
            uncertainWrite_ = Operation::None;
            stopAcknowledged_ = false;
            confirmation_ = Operation::None;
            state_.communicationDegraded = false;
            failed_(r.result, now);
        } else {
            if (config_.serial.hasFeedback && (operation_ == Operation::Run || operation_ == Operation::Setpoint))
                uncertainWrite_ = operation_;
            else if (config_.serial.hasFeedback && uncertainWrite_ == Operation::None &&
                     (operation_ == Operation::Feedback || operation_ == Operation::Status ||
                      operation_ == Operation::ModeRead))
                reconnectRead_ = firstRead_();
            linkFailure_(r.result, now);
        }
        return;
    }
    if (operation_ == Operation::ModeRead) {
        if (r.registerCount != 1) { failed_(MODBUS_RESULT_PROTOCOL_ERROR, now); return; }
        // The level on record belongs to the previous mode's setpoint register.
        if (!modeValid_ || lastModeValue_ != r.values[0]) levelValid_ = false;
        lastModeValue_ = r.values[0];
        modeAt_ = now; modeValid_ = modeFresh_ = true;
        lastCommunicationAtMs_ = now;
        communicationResponseSeen_ = true;
        return; // The status read that requested it follows immediately.
    }
    if (operation_ == Operation::Limits) {
        // Polytropic register 58 uses tenths of a degree, like setpoint 1001.
        const float maximumCelsius = r.values[0] / 10.0f;
        limitValid_ = r.registerCount == 1 && maximumCelsius >= 25.0f && maximumCelsius <= 60.0f;
        if (!limitValid_) { failed_(MODBUS_RESULT_PROTOCOL_ERROR, now); return; }
        maximumTemperature_ = maximumCelsius; limitRevision_ = sentRevision_;
    }
    const bool moreReads = reconnectRead_ == Operation::Status;
    if (!moreReads) {
        communicationFailures_ = 0;
        recoveryRound_ = false;
        state_.communicationDegraded = false;
    }
    state_.online = true;
    if (!moreReads) state_.error = 0;
    switch (operation_) {
        case Operation::Setpoint:
            speedRevision_ = sentRevision_;
            if (!sentTarget_.running) {
                commandAcknowledged_(now);
            }
            break;
        case Operation::Run:
            if (config_.serial.control == PoolSerialControl::SeparateRun && !sentTarget_.running) {
                // Stop is acknowledged before preparing the independent setpoint.
                stopAcknowledged_ = true;
                state_.applied.running = false;
                state_.appliedValid = false;
                state_.phase = PoolCommandPhase::Pending;
                state_.changedAtMs = now;
            } else {
                commandAcknowledged_(now);
            }
            break;
        case Operation::ModeWrite:
            modeRevision_ = sentRevision_;
            break;
        case Operation::Status:
            lastStatusWord_ = r.values[0];
            state_.observed.running = (r.values[0] & config_.serial.runningMask) != 0;
            if (config_.serial.separateMode) {
                state_.observed.mode = target_.mode;
                for (uint8_t mode = 0; mode < config_.serial.modes.count; ++mode)
                    if (config_.serial.modes.options[mode].value == lastModeValue_) state_.observed.mode = mode;
                // Complete the observation without waiting for the next poll.
                if (!levelValid_) { pollLevel_ = true; pollTelemetry_ = false; nextPollAt_ = now; }
            }
            if (config_.serial.model == PoolSerialModel::Polytropic) {
                // A stopped PAC reports no meaningful mode bits; retain the
                // last configured mode instead of silently selecting index 0.
                state_.observed.mode = target_.mode;
                const uint16_t modeBits = uint16_t(lastStatusWord_ & 0x0FU);
                for (uint8_t mode = 0; mode < config_.serial.modes.count; ++mode) {
                    if (state_.observed.running &&
                        (config_.serial.modes.options[mode].value & 0x0FU) == modeBits) {
                        state_.observed.mode = mode;
                        break;
                    }
                }
            }
            statusAt_ = now; statusValid_ = true; break;
        case Operation::Feedback: {
            const auto& c = config_.serial;
            const bool inverPro = poolSerialInverPro(c.model);
            if (inverPro && r.registerCount != kInverProBlocks[0].count) {
                statusValid_ = levelValid_ = false;
                failed_(MODBUS_RESULT_PROTOCOL_ERROR, now);
                return;
            }
            const int32_t raw = poolRegisterNumber(r.values[inverPro ? POOL_INVERPRO_CAPACITY : 0],
                                                   c.feedbackType == PoolRegisterValueType::Signed16);
            state_.observed.setpoint = raw * c.feedbackUnitsPerRaw + c.feedbackOffset;
            levelAt_ = now; levelValid_ = true;
            if (inverPro) {
                state_.observed.running = (r.values[POOL_INVERPRO_STATUS] & 1U) != 0;
                state_.deviceFaults = r.values[POOL_INVERPRO_FAULTS];
                auto& t = state_.telemetry;
                for (uint8_t i = 0; i < kInverProBlocks[0].count; ++i) t.raw[kInverProBlocks[0].offset + i] = r.values[i];
                t.readAtMs[0] = now; t.validBlocks |= 1U;
                statusAt_ = now; statusValid_ = true;
            } else if (c.runningSource == PoolRunningSource::DeviceStatus) {
                if (!r.aquaGem.valid) { statusValid_ = levelValid_ = false; failed_(MODBUS_RESULT_PROTOCOL_ERROR, now); return; }
                state_.observed.running = (r.aquaGem.status & 1) != 0;
                state_.deviceFaults = r.aquaGem.faults;
                // First successful read is the conservative earliest known
                // power-on time. Re-arm after a confirmed communication loss.
                if (c.model == PoolSerialModel::AquaGem &&
                    (!aquaGemFirstRead_ || state_.communicationLost)) {
                    aquaGemFirstRead_ = true;
                    aquaGemWriteReadyAtMs_ = now + AquaGemPowerOnDelayMs;
                    LOGI("AquaGem power-on guard active: first_read_ms=%lu writes_after_ms=%lu",
                         (unsigned long)now, (unsigned long)aquaGemWriteReadyAtMs_);
                    state_.communicationLost = false;
                }
                statusAt_ = now; statusValid_ = true;
            } else if (c.runningSource == PoolRunningSource::FeedbackThreshold) {
                state_.observed.running = state_.observed.setpoint > c.runningThreshold;
                statusAt_ = now; statusValid_ = true;
            }
            break;
        }
        default: break;
    }
    if (operation_ == Operation::Status || operation_ == Operation::Feedback) {
        lastCommunicationAtMs_ = now;
        communicationResponseSeen_ = true;
    }
    const bool readRun = operation_ == firstRead_();
    if (readRun) observeRunning_(now);
    if (readRun && state_.appliedValid && state_.appliedRevision == revision_ &&
        state_.observed.running == target_.running && modeMatches_(lastStatusWord_, target_))
        runVerified_ = true;
    if (uncertainWrite_ != Operation::None) {
        reconcileWrite_(now);
        return;
    }
    if (reconnectRead_ != Operation::None) finishReconnectRead_(moreReads, now);
    if (operation_ == confirmation_) {
        confirmation_ = operation_ == Operation::Status ? Operation::Feedback : Operation::None;
        if (confirmation_ == Operation::None) {
            nextPollAt_ = now + config_.serial.pollMs;
        }
    }
    state_.changedAtMs = now;
}
void SerialDeviceDriver::tick(uint32_t now, bool enabled)
{
    if (enabled && !communicationMonitoringStarted_) {
        communicationMonitoringStarted_ = true;
        lastCommunicationAtMs_ = now;
    }
    // Do not start the delivery budget while AquaGem cannot accept commands.
    const bool aquaGemWaiting = config_.serial.model == PoolSerialModel::AquaGem &&
        (!aquaGemFirstRead_ || !due(now, aquaGemWriteReadyAtMs_));
    if (enabled && !deliveryStarted_ && !aquaGemWaiting) {
        deliveryStarted_ = true;
        deliveryAt_ = now;
    }
    // The delivery clock starts only when the device is permitted to accept
    // a write. In particular, AquaGem's 60-second power-on hold must never
    // consume the ordinary 15-second command timeout before any RS485 write.
    if (enabled && deliveryStarted_ && target_.running && !runVerified_ &&
        uint32_t(now - deliveryAt_) >= DeliveryBudgetMs && !deliveryExpired_) {
        if (transaction_ != MODBUS_TRANSACTION_INVALID) bus_->cancelOwner(bus_->ctx, owner_);
        transaction_ = MODBUS_TRANSACTION_INVALID;
        operation_ = confirmation_ = uncertainWrite_ = reconnectRead_ = Operation::None;
        deliveryExpired_ = true;
        state_.phase = PoolCommandPhase::Expired;
        state_.changedAtMs = now;
    }
    if (!enabled && !frozen_) {
        bus_->cancelOwner(bus_->ctx, owner_); transaction_ = MODBUS_TRANSACTION_INVALID;
    }
    frozen_ = !enabled;
    if (transaction_ != MODBUS_TRANSACTION_INVALID) {
        ModbusResponse r{};
        const auto result = bus_->poll(bus_->ctx, transaction_, &r);
        if (result != MODBUS_RESULT_NOT_READY) {
            if (result == MODBUS_RESULT_OK) consume_(r, now);
            else { r.result = result; consume_(r, now); }
            transaction_ = MODBUS_TRANSACTION_INVALID; operation_ = Operation::None;
        }
    }
    if (config_.serial.hasFeedback) {
        const PoolFeedbackQuality previousQuality = state_.quality;
        const bool observationRecent = statusValid_ && levelValid_ &&
            uint32_t(now - statusAt_) <= config_.serial.staleMs &&
            uint32_t(now - levelAt_) <= config_.serial.staleMs;
        state_.observedValid = observationRecent;
        state_.quality = state_.observedValid ? PoolFeedbackQuality::Confirmed :
            (statusValid_ || levelValid_ ? PoolFeedbackQuality::Stale : PoolFeedbackQuality::Unknown);
        if (statusValid_ && levelValid_) {
            state_.hasObservation = true;
            state_.observedAtMs = uint32_t(now - statusAt_) > uint32_t(now - levelAt_) ? statusAt_ : levelAt_;
        }
        const bool wasLost = state_.communicationLost;
        const bool wasFresh = state_.communicationFresh;
        const uint32_t communicationAge = uint32_t(now - lastCommunicationAtMs_);
        state_.communicationFresh = communicationResponseSeen_ &&
            communicationAge <= config_.serial.staleMs;
        state_.communicationLost = communicationMonitoringStarted_ && communicationAge > config_.serial.staleMs;
        state_.online = state_.communicationFresh;
        if (state_.communicationFresh && !wasFresh) {
            LOGI("RS485 communication fresh rev=%lu age_ms=%lu",
                 (unsigned long)revision_, (unsigned long)communicationAge);
        }
        if (state_.communicationLost && !wasLost) {
            LOGE("RS485 communication lost rev=%lu age_ms=%lu threshold_ms=%lu cause=%s",
                 (unsigned long)revision_, (unsigned long)communicationAge,
                 (unsigned long)config_.serial.staleMs,
                 state_.communicationDegraded ? "no_recent_valid_response" : "observation_expired");
        }
        if (state_.quality == PoolFeedbackQuality::Stale &&
            previousQuality != PoolFeedbackQuality::Stale) {
            LOGW("RS485 observation stale rev=%lu age_status_ms=%lu age_feedback_ms=%lu threshold_ms=%lu reason=observation_age_exceeded",
                 (unsigned long)revision_, (unsigned long)(now - statusAt_),
                 (unsigned long)(now - levelAt_),
                 (unsigned long)config_.serial.staleMs);
        }
        if (!state_.communicationLost && wasLost) {
            LOGI("RS485 communication restored rev=%lu age_ms=%lu",
                 (unsigned long)revision_, (unsigned long)communicationAge);
        }
    }
    if (!config_.serial.hasFeedback && uint32_t(now - state_.observedAtMs) >= config_.serial.staleMs) {
        state_.observedValid = false; state_.quality = PoolFeedbackQuality::Stale;
    }
    if (enabled && deliveryStarted_ && !commandConfirmed_ &&
        state_.appliedValid && state_.appliedRevision == revision_ &&
        (uint32_t)(now - deliveryAt_) >=
            (config_.serial.model == PoolSerialModel::AquaGem
                ? AquaGemPowerOnDelayMs + DeliveryBudgetMs : DeliveryBudgetMs))
        deliveryExpired_ = true;
    if (deliveryExpired_) state_.phase = PoolCommandPhase::Expired;
    else if (uncertainWrite_ != Operation::None) state_.phase = PoolCommandPhase::VerifyingWrite;
    else if (state_.appliedValid && state_.appliedRevision == revision_) {
        // A confirmed command stays confirmed. Later changes originate from
        // the RS485 equipment/display and must not be "repaired" by this driver.
        if (!config_.serial.hasFeedback ||
            (confirmation_ == Operation::None && observedTargetReached_()))
            commandConfirmed_ = true;
        state_.phase = commandConfirmed_ ? PoolCommandPhase::Applied : PoolCommandPhase::Confirming;
    }
    for (uint8_t i = 0; i < POOL_TELEMETRY_BLOCKS; ++i) {
        auto& t = state_.telemetry;
        if ((t.validBlocks & (1U << i)) && uint32_t(now - t.readAtMs[i]) > config_.serial.telemetryStaleMs) {
            t.validBlocks &= uint8_t(~(1U << i)); state_.changedAtMs = now;
        }
    }
    if (!writable_(enabled) || transaction_ != MODBUS_TRANSACTION_INVALID || !due(now, retryAt_) || !due(now, nextRequestAt_)) return;
    retryAt_ = 0;
    if (aquaGemWaiting) {
        // Read feedback during the 60-second hold. Any Flow.io target stays
        // pending; never send a premature AquaGem write (including OFF).
        if (due(now, nextPollAt_) && submit_(Operation::Feedback, now))
            nextPollAt_ = now + config_.serial.pollMs;
        return;
    }
    if (!target_.running && !commandConfirmed_ &&
        state_.appliedValid && state_.appliedRevision == revision_ &&
        state_.observedValid && state_.observed.running && confirmation_ == Operation::None &&
        due(now, stopRetryAt_)) {
        // OFF remains pending until physically confirmed. Reissue paced stops
        // without taking the priority reserved for a new safety request.
        if (stopRepeats_ < 3) ++stopRepeats_;
        state_.appliedValid = false;
        stopAcknowledged_ = false;
        recoveryRound_ = true;
    }
    if (reconnectRead_ != Operation::None) {
        submit_(reconnectRead_, now);
        return;
    }
    if (uncertainWrite_ != Operation::None) {
        const bool status = uncertainWrite_ == Operation::Run &&
            config_.serial.runningSource == PoolRunningSource::StatusMask;
        submit_(status ? Operation::Status : Operation::Feedback, now);
        return;
    }
    if (!deliveryExpired_ && (!state_.appliedValid || state_.appliedRevision != revision_)) {
        const bool separate = config_.serial.control == PoolSerialControl::SeparateRun;
        if (separate && !target_.running && !stopAcknowledged_) {
            // Never delay a stop behind a limit read or a setpoint write.
            submit_(Operation::Run, now);
            return;
        }
        if (config_.serial.model == PoolSerialModel::Polytropic) {
            if (!limitValid_ || limitRevision_ != revision_) { submit_(Operation::Limits, now); return; }
            if (target_.setpoint > maximumTemperature_) { failed_(MODBUS_RESULT_INVALID_ARGUMENT, now); return; }
        }
        const bool modePending = config_.serial.separateMode && target_.running && modeRevision_ != revision_ &&
            !(modeKnown_(now) && modeMatches_(0, target_));
        submit_(separate && (!target_.running || speedRevision_ != revision_) ? Operation::Setpoint :
                modePending ? Operation::ModeWrite : Operation::Run, now);
        return;
    }
    if (confirmation_ != Operation::None) {
        state_.phase = PoolCommandPhase::Confirming;
        submit_(confirmation_, now);
        return;
    }
    if (!config_.serial.hasFeedback && !deliveryExpired_ && uint32_t(now - state_.observedAtMs) >= config_.serial.pollMs) {
        // Explicit idempotent register writes refresh devices without readback.
        submit_(Operation::Run, now);
    } else if ((config_.serial.hasFeedback || telemetryMap_.polled()) &&
               due(now, nextPollAt_)) {
        const bool feedbackOnly = config_.serial.runningSource != PoolRunningSource::StatusMask;
        const bool telemetry = telemetryMap_.polled() &&
            (!config_.serial.hasFeedback || pollTelemetry_);
        const Operation next = telemetry ? Operation::Telemetry :
            (feedbackOnly || pollLevel_ ? Operation::Feedback : Operation::Status);
        if (submit_(next, now) && operation_ != Operation::ModeRead) {
            if (!telemetry) pollLevel_ = !pollLevel_;
            pollTelemetry_ = !pollTelemetry_;
            nextPollAt_ = now + config_.serial.pollMs;
        }
    }
}
bool MqttDeviceDriver::begin(const PoolDriverConfig& config, const IOServiceV2*, const ModbusMasterService*, uint8_t owner)
{
    if (!mqtt_ || !mqtt_->enqueue || !mqtt_->isConnected || !owner ||
        config.capabilities.kind != PoolControlKind::Mqtt || !validatePoolDriverConfig(config)) return false;
    config_ = config;
    owner_ = owner;
    return true;
}

void MqttDeviceDriver::tick(uint32_t now, bool enabled)
{
    enabled_ = enabled;
    const bool connected = mqtt_->isConnected(mqtt_->ctx);
    // A live binding change alone must not issue an unsolicited command.
    if (passive_ && !target_.running && revision_ == 1 && connected && enabled) {
        if (!pendingRevision_) {
            pendingRevision_ = revision_;
            pendingAt_ = now;
        }
        if (now - pendingAt_ < config_.mqtt.timeoutSec * 1000U) return;
    }
    passive_ = false;
    const uint32_t timeout = config_.mqtt.timeoutSec * 1000U;
    if (pendingRevision_ != revision_) {
        pendingRevision_ = revision_;
        pendingAt_ = now;
        queued_ = false;
        state_.appliedValid = state_.observedValid = state_.communicationFresh = false;
    }
    const bool expired = revision_ &&
        now - (state_.observedValid ? state_.observedAtMs : pendingAt_) >= timeout;
    if (!connected || expired || !enabled) {
        if (!state_.communicationLost)
            LOGW("MQTT communication lost slot=%u rev=%lu connected=%u expired=%u enabled=%u",
                 owner_-1, (unsigned long)revision_, connected, expired, enabled);
        state_.online = state_.observedValid = state_.appliedValid = state_.communicationFresh = false;
        state_.communicationLost = true;
        state_.quality = PoolFeedbackQuality::Stale;
        state_.phase = enabled ? PoolCommandPhase::Expired : PoolCommandPhase::Frozen;
        builtRevision_ = sentRevision_ = 0;
        pendingAt_ = now;
        queued_ = false;
    }
    // Never replay an ON after feedback loss. The normal safety loop must
    // request OFF first, and a fresh observation is required for recovery.
    if (!connected || !enabled || !revision_ || (target_.running && state_.communicationLost)) return;
    if (sentRevision_ == revision_ && (state_.observedValid && state_.observed.running == target_.running)) return;
    if (sentRevision_ == revision_ && (target_.running || now - lastQueue_ < 5000U)) return;
    if (queued_ && now - lastQueue_ < 1000U) return;
    lastQueue_ = now;
    queued_ = mqtt_->enqueue(mqtt_->ctx, ProducerId, owner_, uint8_t(MqttPublishPriority::High), 0);
}

MqttBuildResult MqttDeviceDriver::build(MqttBuildContext& out, uint32_t now)
{
    if (!queued_ || !enabled_ || !revision_ || !mqtt_->isConnected(mqtt_->ctx) ||
        (target_.running && state_.communicationLost)) return MqttBuildResult::NoLongerNeeded;
    const auto& m = config_.mqtt;
    const auto* payload = target_.running ? m.on : m.off;
    const size_t topicLen = strlen(m.commandTopic), payloadLen = strlen(payload);
    if (topicLen >= out.topicCapacity || payloadLen >= out.payloadCapacity) return MqttBuildResult::PermanentError;
    memcpy(out.topic, m.commandTopic, topicLen + 1);
    memcpy(out.payload, payload, payloadLen + 1);
    out.topicLen = topicLen; out.payloadLen = payloadLen;
    out.retain = false;
    out.qos = 0; // No durable replay. The device's own feedback confirms execution.
    builtRevision_ = revision_;
    builtAt_ = now;
    return MqttBuildResult::Ready;
}

void MqttDeviceDriver::published()
{
    // Building the payload is not proof of transmission. On failure the
    // broker task can retry, always rebuilding from the current target.
    if (!builtRevision_ || builtRevision_ != revision_) {
        return;
    }
    queued_ = false;
    sentRevision_ = builtRevision_;
    sentAt_ = builtAt_;
    state_.phase = PoolCommandPhase::Confirming;
    state_.appliedValid = state_.observedValid = state_.communicationFresh = false;
    state_.quality = PoolFeedbackQuality::Unknown;
}

bool MqttDeviceDriver::observe(bool running, uint32_t receivedMs, uint32_t now, bool allowExternal)
{
    // A new route can report its initial state before any local publish.
    // This is observation only. A running device still requires a safe stop.
    if (passive_ && enabled_ && pendingRevision_ == revision_ &&
        int32_t(receivedMs - pendingAt_) >= 0 && now - receivedMs < config_.mqtt.timeoutSec * 1000U &&
        mqtt_->isConnected(mqtt_->ctx)) {
        state_.observed = {running, config_.capabilities.startup};
        state_.online = state_.observedValid = state_.hasObservation = state_.communicationFresh = true;
        state_.observedAtMs = state_.changedAtMs = pendingAt_ = receivedMs;
        state_.quality = PoolFeedbackQuality::Confirmed;
        if (running) passive_ = false;
        return false;
    }
    if (!enabled_ || !sentRevision_ || sentRevision_ != revision_ ||
        int32_t(receivedMs - sentAt_) < 0 || now - receivedMs >= config_.mqtt.timeoutSec * 1000U ||
        !mqtt_->isConnected(mqtt_->ctx)) {
        return false;
    }
    // A confirmed command is complete. A later live switch event may
    // change the guided baseline without publishing an echo to the relay.
    if (state_.observedValid && int32_t(receivedMs - state_.observedAtMs) < 0) return false;
    const bool adopted = allowExternal && running != target_.running &&
        state_.appliedValid && state_.appliedRevision == revision_ &&
        state_.observedValid && !state_.communicationLost &&
        receivedMs - state_.observedAtMs < config_.mqtt.timeoutSec * 1000U;
    if (adopted) target_.running = running;
    state_.observed = {running, config_.capabilities.startup};
    state_.online = state_.observedValid = state_.hasObservation = state_.communicationFresh = true;
    if (running == target_.running) state_.communicationLost = false;
    state_.observedAtMs = state_.changedAtMs = receivedMs;
    state_.quality = PoolFeedbackQuality::Confirmed;
    state_.appliedValid = running == target_.running;
    state_.phase = state_.appliedValid ? PoolCommandPhase::Applied : PoolCommandPhase::Confirming;
    if (state_.appliedValid) {
        queued_ = false; // Cancel a queued retry when confirmation arrives late.
        state_.applied = target_;
        state_.appliedRevision = revision_;
    }
    return adopted;
}

IPoolDeviceDriver& PoolDeviceDriver::configure(PoolControlKind kind)
{
    switch (kind) {
        case PoolControlKind::Mqtt: driver_.emplace<MqttDeviceDriver>(); break;
        case PoolControlKind::Relay: driver_.emplace<DigitalRelayDriver>(); break;
        case PoolControlKind::Discrete: driver_.emplace<DiscreteSpeedDriver>(); break;
        case PoolControlKind::Analog: driver_.emplace<AnalogSetpointDriver>(); break;
        case PoolControlKind::Rs485: driver_.emplace<SerialDeviceDriver>(); break;
    }
    return get();
}
IPoolDeviceDriver& PoolDeviceDriver::get()
{
    return std::visit([](auto& driver) -> IPoolDeviceDriver& { return driver; }, driver_);
}

float poolCalibratedFlow(const PoolDriverConfig& c, float value)
{
    if (!c.flowPointCount || !std::isfinite(value)) return NAN;
    if (value < c.flowPoints[0].setpoint || value > c.flowPoints[c.flowPointCount-1].setpoint) return NAN;
    for (uint8_t i = 0; i < c.flowPointCount; ++i) {
        const auto& point = c.flowPoints[i];
        if (value == point.setpoint) return point.litresPerHour;
        if (value < point.setpoint && i) {
            const auto& prev = c.flowPoints[i-1];
            const float ratio = (value - prev.setpoint) / (point.setpoint - prev.setpoint);
            return prev.litresPerHour + ratio * (point.litresPerHour - prev.litresPerHour);
        }
    }
    return NAN;
}
