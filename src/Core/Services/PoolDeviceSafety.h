#pragma once
#include "PoolActuatorTypes.h"

// Local output errors retain the original fail-safe policy. An RS485 exchange
// failure degrades communication; only loss beyond the freshness window
// invalidates the operator's demand.
inline bool poolFeedbackInhibitsRun(PoolControlKind kind, const PoolDeviceFeedback& feedback)
{
    if (feedback.error && !feedback.communicationDegraded) return true;
    if ((kind == PoolControlKind::Rs485 || kind == PoolControlKind::Mqtt) && feedback.communicationLost) return true;
    return kind != PoolControlKind::Rs485 && feedback.quality == PoolFeedbackQuality::Stale;
}

inline bool poolMirrorOn(const PoolDeviceFeedback& feedback, bool bootConfirmed, bool safe)
{
    return bootConfirmed && safe && !feedback.communicationLost && feedback.observedValid &&
        feedback.quality == PoolFeedbackQuality::Confirmed && feedback.observed.running;
}

inline bool poolEquipmentMirrorOn(PoolControlKind kind, const PoolDeviceFeedback& feedback,
                                  bool serialBootConfirmed, bool safe)
{
    if (kind == PoolControlKind::Rs485) return poolMirrorOn(feedback, serialBootConfirmed, safe);
    if (kind == PoolControlKind::Mqtt) return poolMirrorOn(feedback, feedback.appliedValid &&
        feedback.phase == PoolCommandPhase::Applied && !feedback.error, safe);
    // Local drivers report the actual output level, not a sensor-confirmed rotation.
    return safe && !feedback.error && feedback.appliedValid && feedback.applied.running &&
        feedback.observedValid && feedback.observed.running && feedback.phase == PoolCommandPhase::Applied;
}

enum class PoolDependencyState : uint8_t { Ready, Off, Slow, Fault, Unconfirmed };

inline PoolDependencyState poolDependencyState(const PoolDriverConfig& config, const PoolDeviceFeedback& parent,
                                               bool parentRequestedOn, bool continuingHeat, uint32_t now,
                                               uint8_t slot = UINT8_MAX)
{
    using State = PoolDependencyState;
    const uint32_t bit = slot < EquipmentValueSlots ? (1U << slot) : 0;
    const bool specific = config.dependencyOverrides & bit;
    const float minimum = specific ? config.dependencyLevels[slot] : config.dependencyMinimum;
    const bool confirmed = specific ? bool(config.dependencyConfirmed & bit) : config.requireConfirmedDependency;
    if (!parentRequestedOn || !parent.observed.running) return State::Off;
    if (!(parent.observed.setpoint >= minimum)) return State::Slow;
    if (parent.error && !parent.communicationDegraded) return State::Fault;
    const bool permitted = parent.observedValid
        ? !confirmed || parent.quality == PoolFeedbackQuality::Confirmed
        : !confirmed && continuingHeat && config.verifiedFlowGraceMs && parent.hasObservation &&
            now - parent.observedAtMs <= config.verifiedFlowGraceMs;
    return permitted ? State::Ready : State::Unconfirmed;
}

inline bool poolDependencyPermitsRun(const PoolDriverConfig& config, const PoolDeviceFeedback& parent,
                                     bool parentRequestedOn, bool continuingHeat, uint32_t now,
                                     uint8_t slot = UINT8_MAX)
{
    return poolDependencyState(config, parent, parentRequestedOn, continuingHeat, now, slot) ==
        PoolDependencyState::Ready;
}

// Without a configured upstream device the local flow switch is the proof
// of circulation. Only an explicitly commissioned hold may use an old sample.
inline bool poolLocalFlowPermitsHeat(const PoolDriverConfig& config, const PoolDeviceFeedback& heater,
                                     bool continuingHeat, uint32_t now)
{
    const auto& t = heater.telemetry;
    if (!poolHeaterFlowDetected(config.serial.telemetryProfile, t)) return false;
    const uint32_t age = now - t.readAtMs[0];
    if ((t.validBlocks & 1U) && age <= config.serial.telemetryStaleMs) return true;
    return continuingHeat && config.verifiedFlowGraceMs && age <= config.verifiedFlowGraceMs;
}
