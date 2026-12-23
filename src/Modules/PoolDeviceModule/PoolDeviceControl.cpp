#include "Core/Values/SerialEquipmentValues.h"
/**
 * @file PoolDeviceControl.cpp
 * @brief Service adapter, counter rollover and control-loop logic for pool devices.
 */

#include "PoolDeviceModule.h"
#include "Core/Services/PoolDeviceSafety.h"
#include "Core/Values/PoolDeviceValues.h"
#include "Core/Values/VolumeUnits.h"
#include "Core/Values/InternalAnalogSources.h"
static_assert(POOL_DEVICE_MAX <= ValueIds::PoolTankSlots, "Tank source catalog too small");
#include <esp_timer.h>
#include "Core/BufferUsageTracker.h"
#include "Domain/Pool/PoolDeviceSlots.h"
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::PoolDeviceModule)
#include "Core/ModuleLog.h"
#include "Modules/Network/TimeModule/TimeRuntime.h"
#include "Modules/PoolDeviceModule/PoolDeviceRuntime.h"
#include <Arduino.h>
#include <climits>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace {
struct Fixed3 {
    unsigned long long whole = 0ULL;
    unsigned frac = 0U;
};

bool isFiniteNonNegative_(float value)
{
    return isfinite(value) && value >= 0.0f;
}

Fixed3 fixed3FromMl_(float value)
{
    if (!isFiniteNonNegative_(value)) return Fixed3{};

    const double scaled = ((double)value * 1000.0) + 0.5;
    const unsigned long long milli = (scaled >= (double)ULLONG_MAX)
        ? ULLONG_MAX
        : (unsigned long long)scaled;
    return Fixed3{milli / 1000ULL, (unsigned)(milli % 1000ULL)};
}
} // namespace

uint8_t PoolDeviceModule::activeCount_() const
{
    if (!lockState_()) return 0;
    uint8_t count = 0;
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        if (slots_[i].used) ++count;
    }
    unlockState_();
    return count;
}

void PoolDeviceModule::fillMetaLocked_(uint8_t slot, PoolDeviceSvcMeta* outMeta) const
{
    // Caller holds stateMutex_. This helper never waits or allocates.
    const PoolDeviceSlot& s = slots_[slot];
    *outMeta = PoolDeviceSvcMeta{};
    outMeta->slot = slot;
    outMeta->used = 1;
    outMeta->type = s.def.type;
    outMeta->enabled = s.def.enabled ? 1U : 0U;
    outMeta->blockReason = s.blockReason;
    outMeta->interlockState = s.interlockState;
    outMeta->ioId = s.ioId;
    outMeta->capabilities = s.driverConfig.capabilities;
    outMeta->driverReady = s.driverReady;
    outMeta->serialHasReadback = s.driverConfig.capabilities.kind == PoolControlKind::Rs485 &&
        s.driverConfig.serial.hasFeedback;
    outMeta->serialStartupPending =
        outMeta->serialHasReadback && !s.rs485BootCommandConfirmed;
    outMeta->guidedOn = s.desiredOn;
    outMeta->guidedTarget = s.desired;
    outMeta->runModes = s.driverConfig.serial.modes;
    outMeta->telemetryProfile = s.driverConfig.serial.telemetryProfile;
    outMeta->outputCount = poolRemoteControl(s.driverConfig.capabilities.kind) ? 0 :
        (s.driverConfig.capabilities.kind == PoolControlKind::Discrete ? s.driverConfig.capabilities.stepCount : 1);
    for (uint8_t i = 0; i < outMeta->outputCount; ++i) outMeta->outputs[i] = s.driverConfig.outputs[i];
    outMeta->commandSlot = s.def.commandSlot;
    outMeta->control = s.overrideTimer.presentation(uint64_t(esp_timer_get_time()) / 1000, s.control);
    outMeta->flowLPerHour = s.def.flowLPerHour;
    strncpy(outMeta->runtimeId, s.id, sizeof(outMeta->runtimeId) - 1);
    outMeta->runtimeId[sizeof(outMeta->runtimeId) - 1] = '\0';
    strncpy(outMeta->label, s.def.label, sizeof(outMeta->label) - 1);
    outMeta->label[sizeof(outMeta->label) - 1] = '\0';
}

PoolDeviceSvcStatus PoolDeviceModule::svcMetaImpl_(uint8_t slot, PoolDeviceSvcMeta* outMeta) const
{
    if (!outMeta) return POOLDEV_SVC_ERR_INVALID_ARG;
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) {
        unlockState_();
        return POOLDEV_SVC_ERR_UNKNOWN_SLOT;
    }
    fillMetaLocked_(slot, outMeta);
    unlockState_();
    return POOLDEV_SVC_OK;
}

PoolDeviceSvcStatus PoolDeviceModule::svcReadActualOnImpl_(uint8_t slot, uint8_t* outOn, uint32_t* outTsMs) const
{
    if (!outOn) return POOLDEV_SVC_ERR_INVALID_ARG;
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    if (slot >= POOL_DEVICE_MAX) {
        unlockState_();
        return POOLDEV_SVC_ERR_UNKNOWN_SLOT;
    }
    const PoolDeviceSlot& s = slots_[slot];
    if (!s.used) {
        unlockState_();
        return POOLDEV_SVC_ERR_UNKNOWN_SLOT;
    }
    if (!runtimeReady_) {
        unlockState_();
        return POOLDEV_SVC_ERR_NOT_READY;
    }

    if (!s.feedback.observedValid) { unlockState_(); return POOLDEV_SVC_ERR_NOT_READY; }
    *outOn = s.actualOn ? 1U : 0U;
    if (outTsMs) *outTsMs = s.stateTsMs;
    unlockState_();
    return POOLDEV_SVC_OK;
}

bool PoolDeviceModule::configurationSetpoint_(uint8_t slot, float& out) const
{
    if (poolPersistsRequestedSpeed(slots_[slot].driverConfig)) {
        out = slots_[slot].requestedRpm;
        return true;
    }
    return slots_[slot].driverConfig.capabilities.unit == PoolSetpointUnit::Celsius &&
        poolConfigurationSvc_ && poolConfigurationSvc_->getDeviceSetpoint &&
        poolConfigurationSvc_->getDeviceSetpoint(poolConfigurationSvc_->ctx, slot, &out);
}

void PoolDeviceModule::syncConfigurationSetpoint_(uint8_t slot)
{
    auto& s = slots_[slot];
    auto target = s.desired;
    if (configurationSetpoint_(slot, target.setpoint) && validatePoolTarget(s.driverConfig, target))
        s.desired = target;
}


void PoolDeviceModule::adoptSerialFeedback_(uint8_t slot, uint32_t nowMs)
{
    auto& s = slots_[slot];
    // A temporary run command must never be adopted as the persistent guided
    // baseline. Once the lease ends, the new guided revision is authoritative.
    if (s.overrideTimer.active() || s.overrideTimer.pendingSave()) return;
    if (s.driverConfig.capabilities.kind != PoolControlKind::Rs485 ||
        !s.driverConfig.serial.hasFeedback || !s.feedback.observedValid ||
        !s.feedback.hasObservation || !s.revision ||
        !s.rs485BootCommandConfirmed ||
        (s.feedback.phase != PoolCommandPhase::Expired &&
         (s.feedback.phase != PoolCommandPhase::Applied ||
          s.feedback.appliedRevision != s.revision)) ||
        s.bootResumePending || s.blockReason != POOL_DEVICE_BLOCK_NONE ||
        poolFeedbackInhibitsRun(s.driverConfig.capabilities.kind, s.feedback)) return;

    // Require a genuinely new complete observation; control ticks do not
    // count as physical changes. No stale reading may roll back a new request.
    const uint32_t stamp = s.feedback.observedAtMs;
    if (stamp == s.rs485LastObservationMs) return;
    s.rs485LastObservationMs = stamp;

    PoolDeviceTarget adopted = s.desired;
    adopted.running = s.feedback.observed.running;
    const auto model = s.driverConfig.serial.model;
    if (poolSerialHeatPump(model)) {
        adopted.setpoint = s.feedback.observed.setpoint;
        adopted.mode = s.feedback.observed.mode;
    } else if (model == PoolSerialModel::AquaGem) {
        // AquaGem returns MEASURED RPM, not a distinct target register.
        // Infer a locally changed target only after sustained stable running
        // feedback. Do not copy transient startup/ramping RPM to NVS.
        if (!adopted.running || !isfinite(s.feedback.observed.setpoint) ||
            s.feedback.observed.setpoint < s.driverConfig.capabilities.minimum ||
            s.feedback.observed.setpoint > s.driverConfig.capabilities.maximum) {
            s.aquaStableValid = false;
        } else {
            const float rpm = roundf(s.feedback.observed.setpoint / 50.0f) * 50.0f;
            if (!s.aquaStableValid || fabsf(rpm - s.aquaStableRpm) > 25.0f) {
                s.aquaStableRpm = rpm;
                s.aquaStableSinceMs = nowMs;
                s.aquaStableValid = true;
            } else if (uint32_t(nowMs - s.aquaStableSinceMs) >= 15000U &&
                       fabsf(rpm - adopted.setpoint) >= 75.0f) {
                adopted.setpoint = rpm;
            }
        }
    } else {
        // Custom RS485 feedback may represent an actual measurement rather
        // than its target: adopt running state, not arbitrary setpoint units.
    }

    if (!validatePoolTarget(s.driverConfig, adopted) ||
        !dependenciesSatisfied_(slot, s.effective.running)) return;
    const bool runningChanged = adopted.running != s.desired.running;
    const bool setpointChanged = fabsf(adopted.setpoint - s.desired.setpoint) >
        s.driverConfig.serial.feedbackUnitsPerRaw * 0.5f;
    const bool modeChanged = adopted.mode != s.desired.mode;
    if (!runningChanged && !setpointChanged && !modeChanged) return;

    if (setpointChanged) {
        float configured = 0.0f;
        if (configurationSetpoint_(slot, configured) &&
            fabsf(configured - adopted.setpoint) > 0.0001f) {
            const bool persisted = poolPersistsRequestedSpeed(s.driverConfig)
                ? cfgStore_ && cfgStore_->set(cfgRequestedRpmVar_[slot], adopted.setpoint)
                : poolConfigurationSvc_ && poolConfigurationSvc_->setDeviceSetpoint &&
                  poolConfigurationSvc_->setDeviceSetpoint(poolConfigurationSvc_->ctx, slot, adopted.setpoint);
            if (!persisted) {
                LOGW("RS485 adoption slot=%u could not persist external setpoint", (unsigned)slot);
                return;
            }
        }
    }
    s.desired = adopted;
    s.desiredOn = adopted.running;
    // This is a readback adoption, not a new local command revision.
    s.effective = adopted;
    LOGI("RS485 external control adopted slot=%u model=%u run=%u setpoint=%.2f mode=%u",
         (unsigned)slot, (unsigned)model, adopted.running ? 1U : 0U,
         (double)adopted.setpoint, (unsigned)adopted.mode);
}

PoolDeviceSvcStatus PoolDeviceModule::svcSetRunningImpl_(uint8_t slot, uint8_t on)
{ return setRunning_(slot, on, false); }

PoolDeviceSvcStatus PoolDeviceModule::svcSetManualRunningImpl_(uint8_t slot, uint8_t on)
{ return setRunning_(slot, on, true); }

PoolDeviceSvcStatus PoolDeviceModule::svcSetRunningAtSetpointImpl_(uint8_t slot, uint8_t on, float setpoint)
{ return setRunning_(slot, on, false, &setpoint); }

PoolDeviceSvcStatus PoolDeviceModule::setRunning_(uint8_t slot, uint8_t on, bool manual, const float* setpoint,
                                                  PoolRefusalDetail* why)
{
    if (!lockState_()) {
        if (why) why->reason = PoolRefusal::Busy;
        return POOLDEV_SVC_ERR_NOT_READY;
    }
    if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) { unlockState_(); return POOLDEV_SVC_ERR_UNKNOWN_SLOT; }
    auto target = slots_[slot].desired;
    target.running = on != 0;
    // ON/OFF commands retain the configuration-owned temperature even if the
    // configuration changed since the previous control tick.
    (void)configurationSetpoint_(slot, target.setpoint);
    if (setpoint) target.setpoint = *setpoint;
    const auto result = setTarget_(slot, &target, manual, why);
    unlockState_();
    return result;
}

PoolDeviceSvcStatus PoolDeviceModule::svcSetTargetImpl_(uint8_t slot, const PoolDeviceTarget* target)
{ return setTarget_(slot, target, false); }

PoolDeviceSvcStatus PoolDeviceModule::setTarget_(uint8_t slot, const PoolDeviceTarget* target, bool manual,
                                                 PoolRefusalDetail* why)
{
    const auto because = [why](PoolRefusal reason) { if (why) why->reason = reason; };
    if (!target) return POOLDEV_SVC_ERR_INVALID_ARG;
    if (manual && poolConfigurationSvc_ && poolConfigurationSvc_->manualControlAllowed &&
        !poolConfigurationSvc_->manualControlAllowed(poolConfigurationSvc_->ctx, slot))
    {
        because(PoolRefusal::Controller);
        return POOLDEV_SVC_ERR_INTERLOCK;
    }
    if (!lockState_()) {
        // A manual PAC command reaching this point already passed the HMI
        // parser. Diagnose a lock failure separately from an offline driver.
        if (manual) LOGW("PoolDevice manual NotReady: state lock slot=%u requestedOn=%u",
                         (unsigned)slot, target->running ? 1U : 0U);
        because(PoolRefusal::Busy);
        return POOLDEV_SVC_ERR_NOT_READY;
    }
    auto finish = [this](PoolDeviceSvcStatus status) { unlockState_(); return status; };
    if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) return finish(POOLDEV_SVC_ERR_UNKNOWN_SLOT);
    auto& s = slots_[slot];
    if (s.driverConfig.capabilities.kind == PoolControlKind::Mqtt && (manual || target->running != s.desiredOn)) {
        if (target->running && s.feedback.communicationLost) {
            because(PoolRefusal::CommunicationLost);
            return finish(POOLDEV_SVC_ERR_NOT_READY);
        }
    }
    if (manual && !target->running && s.driverConfig.capabilities.kind == PoolControlKind::Mqtt)
        if (auto* mqtt = s.driver.mqtt()) mqtt->requestStop();
    if (!runtimeReady_ || !s.driverReady) {
        if (manual) {
            LOGW("PoolDevice manual NotReady: slot=%u runtimeReady=%u driverReady=%u model=%u requestedOn=%u",
                 (unsigned)slot, runtimeReady_ ? 1U : 0U, s.driverReady ? 1U : 0U,
                 (unsigned)s.driverConfig.serial.model, target->running ? 1U : 0U);
        }
        because(runtimeReady_ ? PoolRefusal::DriverNotReady : PoolRefusal::Starting);
        return finish(POOLDEV_SVC_ERR_NOT_READY);
    }
    if (!validatePoolTarget(s.driverConfig, *target)) return finish(POOLDEV_SVC_ERR_INVALID_ARG);
    if (target->running) {
        if (!s.def.enabled) {
            because(PoolRefusal::Disabled);
            return finish(POOLDEV_SVC_ERR_DISABLED);
        }
        if (maxUptimeReached_(s)) {
            because(PoolRefusal::DailyLimit);
            return finish(POOLDEV_SVC_ERR_MAX_UPTIME);
        }
        if (s.driverConfig.serial.model == PoolSerialModel::Polytropic && poolFlowProtectionActive(s.feedback.telemetry)) {
            because(PoolRefusal::HeaterFlowFault);
            return finish(POOLDEV_SVC_ERR_INTERLOCK);
        }
        if (!dependenciesSatisfied_(slot, s.effective.running, why)) {
            if (s.bootResumePending && !manual && target->running == s.desired.running &&
                target->setpoint == s.desired.setpoint && target->mode == s.desired.mode)
                return finish(POOLDEV_SVC_OK);
            s.interlockState = PoolInterlockState::StartRejected;
            tickDevices_(millis(), false);
            return finish(POOLDEV_SVC_ERR_INTERLOCK);
        }
    }
    if (manual && !s.overrideTimer.cancel(ActuatorOverrideReason::Released)) {
        tickDevices_(millis(), false);
        because(PoolRefusal::SaveFailed);
        return finish(POOLDEV_SVC_ERR_IO);
    }
    float configuredSetpoint = 0;
    if (configurationSetpoint_(slot, configuredSetpoint) && target->setpoint != configuredSetpoint) {
        const bool persisted = poolPersistsRequestedSpeed(s.driverConfig)
            ? cfgStore_ && cfgStore_->set(cfgRequestedRpmVar_[slot], target->setpoint)
            : poolConfigurationSvc_->setDeviceSetpoint &&
                poolConfigurationSvc_->setDeviceSetpoint(poolConfigurationSvc_->ctx, slot, target->setpoint);
        if (!persisted) {
            because(PoolRefusal::SaveFailed);
            return finish(POOLDEV_SVC_ERR_IO);
        }
    }
    // Starts must be durable before actuation. A failed save must never delay
    // a physical stop; the control tick retries that OFF record.
    const bool runningSaved = persistRunning_(slot, target->running);
    if (!runningSaved) because(PoolRefusal::SaveFailed);
    if (!runningSaved && target->running) return finish(POOLDEV_SVC_ERR_IO);
    s.bootResumePending = false;
    s.interlockState = PoolInterlockState::Ready;
    s.retryExpiredCommand = manual && target->running && s.feedback.phase == PoolCommandPhase::Expired;
    if (s.desired.running != target->running || s.retryExpiredCommand)
        LOGI("Request slot=%u source=%s run=%u revision=%lu", slot, manual ? "manual" : "controller",
             target->running, (unsigned long)s.revision);
    s.desired = *target;
    s.desiredOn = target->running;
    tickDevices_(millis(), false);
    return finish(runningSaved ? POOLDEV_SVC_OK : POOLDEV_SVC_ERR_IO);
}

PoolDeviceSvcStatus PoolDeviceModule::svcReadStateImpl_(uint8_t slot, PoolDeviceFeedback* out) const
{
    if (!out) return POOLDEV_SVC_ERR_INVALID_ARG;
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) { unlockState_(); return POOLDEV_SVC_ERR_UNKNOWN_SLOT; }
    *out = slots_[slot].feedback;
    const auto result = slots_[slot].driverReady ? POOLDEV_SVC_OK : POOLDEV_SVC_ERR_NOT_READY;
    unlockState_(); return result;
}

PoolDeviceSvcStatus PoolDeviceModule::svcSetWritesEnabledImpl_(uint8_t enabled)
{
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    if (!runtimeReady_) {
        unlockState_();
        return POOLDEV_SVC_ERR_NOT_READY;
    }

    const bool newValue = (enabled != 0U);
    if (writesEnabled_ == newValue) {
        unlockState_();
        return POOLDEV_SVC_OK;
    }

    writesEnabled_ = newValue;
    if (writesEnabled_) {
        const uint32_t now = millis();
        for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i)
            if (slots_[i].bootResumePending) slots_[i].bootResumeSinceMs = now;
    }
    LOGI("Pool actuator writes %s", writesEnabled_ ? "enabled" : "frozen");
    tickDevices_(millis(), false);
    unlockState_();
    return POOLDEV_SVC_OK;
}

uint8_t PoolDeviceModule::svcWritesEnabledImpl_() const
{
    if (!lockState_()) return 0U;
    const uint8_t out = writesEnabled_ ? 1U : 0U;
    unlockState_();
    return out;
}

PoolDeviceSvcStatus PoolDeviceModule::svcRefillTankImpl_(uint8_t slot, float remainingL)
{
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    if (slot >= POOL_DEVICE_MAX) {
        unlockState_();
        return POOLDEV_SVC_ERR_UNKNOWN_SLOT;
    }
    PoolDeviceSlot& s = slots_[slot];
    if (!s.used) {
        unlockState_();
        return POOLDEV_SVC_ERR_UNKNOWN_SLOT;
    }

    float remaining = remainingL;
    if (remaining < 0.0f) remaining = 0.0f;
    if (s.def.tankCapacityMl > 0.0f && remaining > VolumeUnits::millilitresToLitres(s.def.tankCapacityMl)) {
        remaining = VolumeUnits::millilitresToLitres(s.def.tankCapacityMl);
    }

    s.tankRemainingL = remaining;
    s.forceMetricsCommit = true;
    s.persistDirty = true;
    s.persistImmediate = true;
    if (runtimeReady_) tickDevices_(millis(), false);
    unlockState_();
    return POOLDEV_SVC_OK;
}

void PoolDeviceModule::requestPeriodReconcile_()
{
    portENTER_CRITICAL(&resetMux_);
    periodReconcilePending_ = true;
    portEXIT_CRITICAL(&resetMux_);
}

bool PoolDeviceModule::currentPeriodKeys_(PeriodKeys& out) const
{
    if (!dataStore_) return false;
    if (!timeReady(*dataStore_)) return false;

    time_t now = 0;
    time(&now);
    if (now < (time_t)MIN_VALID_EPOCH_SEC) return false;

    struct tm localNow{};
    if (!localtime_r(&now, &localNow)) return false;

    const uint32_t year = (uint32_t)(localNow.tm_year + 1900);
    const uint32_t month = (uint32_t)(localNow.tm_mon + 1);
    const uint32_t day = (uint32_t)localNow.tm_mday;
    out.day = (year * 10000UL) + (month * 100UL) + day;
    out.month = (year * 100UL) + month;

    const bool weekStartMonday = weekStartMondayFromConfig_();
    const int weekOffset = weekStartMonday ? ((localNow.tm_wday + 6) % 7) : localNow.tm_wday;

    struct tm weekStart = localNow;
    weekStart.tm_hour = 12;
    weekStart.tm_min = 0;
    weekStart.tm_sec = 0;
    weekStart.tm_mday -= weekOffset;
    time_t weekEpoch = mktime(&weekStart);
    if (weekEpoch < (time_t)MIN_VALID_EPOCH_SEC) return false;

    struct tm weekTm{};
    if (!localtime_r(&weekEpoch, &weekTm)) return false;

    const uint32_t weekYear = (uint32_t)(weekTm.tm_year + 1900);
    const uint32_t weekMonth = (uint32_t)(weekTm.tm_mon + 1);
    const uint32_t weekDay = (uint32_t)weekTm.tm_mday;
    out.week = (weekYear * 10000UL) + (weekMonth * 100UL) + weekDay;
    return true;
}

bool PoolDeviceModule::weekStartMondayFromConfig_() const
{
    if (timeSvc_ && timeSvc_->weekStartMonday) {
        return timeSvc_->weekStartMonday(timeSvc_->ctx);
    }
    return true;
}

bool PoolDeviceModule::loadPersistedMetrics_(uint8_t slotIdx, PoolDeviceSlot& slot)
{
    if (slotIdx >= POOL_DEVICE_MAX) return false;
    if (!slot.used) return false;
    if (!cfgStore_) return false;

    const char* runtimeKey = PoolDeviceSlots::kSlots[slotIdx].runtimeKey;
    if (!runtimeKey || runtimeKey[0] == '\0') return false;

    runtimePersistBuf_[slotIdx][0] = '\0';
    size_t actualLen = 0U;
    bool readOk = false;
    if (cfgSvc_ && cfgSvc_->readRuntimeBlob) {
        readOk = cfgSvc_->readRuntimeBlob(cfgSvc_->ctx,
                                          runtimeKey,
                                          runtimePersistBuf_[slotIdx],
                                          sizeof(runtimePersistBuf_[slotIdx]) - 1U,
                                          &actualLen);
    }
    if (!readOk) {
        readOk = cfgStore_->readRuntimeBlob(runtimeKey,
                                            runtimePersistBuf_[slotIdx],
                                            sizeof(runtimePersistBuf_[slotIdx]) - 1U,
                                            &actualLen);
    }
    if (!readOk) {
        return false;
    }
    runtimePersistBuf_[slotIdx][sizeof(runtimePersistBuf_[slotIdx]) - 1U] = '\0';
    if (actualLen >= sizeof(runtimePersistBuf_[slotIdx])) {
        LOGW("Pool device %s runtime blob too large len=%u", slot.id, (unsigned)actualLen);
        runtimePersistBuf_[slotIdx][0] = '\0';
        return false;
    }

    char parseBuf[sizeof(runtimePersistBuf_[0])] = {0};
    strncpy(parseBuf, runtimePersistBuf_[slotIdx], sizeof(parseBuf) - 1);
    parseBuf[sizeof(parseBuf) - 1] = '\0';

    char* save = nullptr;
    auto nextTok = [&save](char* s) -> char* { return strtok_r(s, ",", &save); };

    char* tok = nextTok(parseBuf);
    const bool hasSafetyBudget = tok && strcmp(tok, "v2") == 0;
    if (!hasSafetyBudget && (!tok || strcmp(tok, "v1") != 0)) {
        LOGW("Pool device %s runtime blob invalid header", slot.id);
        return false;
    }

    auto parseU64 = [&](uint64_t& out) -> bool {
        char* t = nextTok(nullptr);
        if (!t || t[0] == '\0') return false;
        char* end = nullptr;
        out = strtoull(t, &end, 10);
        return end && *end == '\0';
    };
    auto parseU32 = [&](uint32_t& out) -> bool {
        char* t = nextTok(nullptr);
        if (!t || t[0] == '\0') return false;
        char* end = nullptr;
        out = (uint32_t)strtoul(t, &end, 10);
        return end && *end == '\0';
    };
    auto parseF32 = [&](float& out) -> bool {
        char* t = nextTok(nullptr);
        if (!t || t[0] == '\0') return false;
        char* end = nullptr;
        out = strtof(t, &end);
        return end && *end == '\0';
    };

    uint64_t runningDay = 0ULL;
    uint64_t runningWeek = 0ULL;
    uint64_t runningMonth = 0ULL;
    uint64_t runningTotal = 0ULL;
    float injectedDay = 0.0f;
    float injectedWeek = 0.0f;
    float injectedMonth = 0.0f;
    float injectedTotal = 0.0f;
    float tank = 0.0f;
    uint32_t dayKey = 0U;
    uint32_t weekKey = 0U;
    uint32_t monthKey = 0U;

    if (!parseU64(runningDay) ||
        !parseU64(runningWeek) ||
        !parseU64(runningMonth) ||
        !parseU64(runningTotal) ||
        !parseF32(injectedDay) ||
        !parseF32(injectedWeek) ||
        !parseF32(injectedMonth) ||
        !parseF32(injectedTotal) ||
        !parseF32(tank) ||
        !parseU32(dayKey) ||
        !parseU32(weekKey) ||
        !parseU32(monthKey)) {
        LOGW("Pool device %s runtime blob parse failed", slot.id);
        return false;
    }

    uint64_t unconfirmedDay = 0;
    if (hasSafetyBudget && !parseU64(unconfirmedDay)) return false;
    if (nextTok(nullptr) != nullptr) {
        LOGW("Pool device %s runtime blob has trailing fields", slot.id);
        return false;
    }

    slot.runningMsDay = runningDay;
    slot.unconfirmedMsDay = unconfirmedDay;
    slot.runningMsWeek = runningWeek;
    slot.runningMsMonth = runningMonth;
    slot.runningMsTotal = runningTotal;
    slot.injectedMlDay = isFiniteNonNegative_(injectedDay) ? injectedDay : 0.0f;
    slot.injectedMlWeek = isFiniteNonNegative_(injectedWeek) ? injectedWeek : 0.0f;
    slot.injectedMlMonth = isFiniteNonNegative_(injectedMonth) ? injectedMonth : 0.0f;
    slot.injectedMlTotal = isFiniteNonNegative_(injectedTotal) ? injectedTotal : 0.0f;
    // The v1 blob encodes all volumes in mL; convert at the persistence boundary.
    slot.tankRemainingL = isFiniteNonNegative_(tank) ? VolumeUnits::millilitresToLitres(tank) : 0.0f;
    slot.dayKey = dayKey;
    slot.weekKey = weekKey;
    slot.monthKey = monthKey;
    slot.hasPersistedMetrics = true;
    slot.persistDirty = false;
    slot.persistImmediate = false;
    return true;
}

bool PoolDeviceModule::persistMetrics_(uint8_t slotIdx, PoolDeviceSlot& slot, uint32_t nowMs)
{
    if (slotIdx >= POOL_DEVICE_MAX) return false;
    if (!slot.used) return false;
    if (!cfgStore_) return false;

    const char* runtimeKey = PoolDeviceSlots::kSlots[slotIdx].runtimeKey;
    if (!runtimeKey || runtimeKey[0] == '\0') return false;

    const Fixed3 injectedDay = fixed3FromMl_(slot.injectedMlDay);
    const Fixed3 injectedWeek = fixed3FromMl_(slot.injectedMlWeek);
    const Fixed3 injectedMonth = fixed3FromMl_(slot.injectedMlMonth);
    const Fixed3 injectedTotal = fixed3FromMl_(slot.injectedMlTotal);
    const Fixed3 tankRemaining = fixed3FromMl_(VolumeUnits::litresToMillilitres(slot.tankRemainingL));

    char encoded[sizeof(runtimePersistBuf_[0])] = {0};
    const int wrote = snprintf(
        encoded, sizeof(encoded),
        "v2,%llu,%llu,%llu,%llu,%llu.%03u,%llu.%03u,%llu.%03u,%llu.%03u,%llu.%03u,%lu,%lu,%lu,%llu",
        (unsigned long long)slot.runningMsDay,
        (unsigned long long)slot.runningMsWeek,
        (unsigned long long)slot.runningMsMonth,
        (unsigned long long)slot.runningMsTotal,
        injectedDay.whole,
        injectedDay.frac,
        injectedWeek.whole,
        injectedWeek.frac,
        injectedMonth.whole,
        injectedMonth.frac,
        injectedTotal.whole,
        injectedTotal.frac,
        tankRemaining.whole,
        tankRemaining.frac,
        (unsigned long)slot.dayKey,
        (unsigned long)slot.weekKey,
        (unsigned long)slot.monthKey,
        (unsigned long long)slot.unconfirmedMsDay);
    if (wrote <= 0 || (size_t)wrote >= sizeof(encoded)) {
        LOGW("Pool device %s runtime persist failed", slot.id);
        return false;
    }
    const size_t encodedLen = strnlen(encoded, sizeof(encoded)) + 1U;
    bool persisted = false;
    if (cfgSvc_ && cfgSvc_->writeRuntimeBlobAsync) {
        persisted = cfgSvc_->writeRuntimeBlobAsync(cfgSvc_->ctx, runtimeKey, encoded, encodedLen);
    }
    if (!persisted) return false;

    strncpy(runtimePersistBuf_[slotIdx], encoded, sizeof(runtimePersistBuf_[slotIdx]) - 1U);
    runtimePersistBuf_[slotIdx][sizeof(runtimePersistBuf_[slotIdx]) - 1U] = '\0';
    BufferUsageTracker::note(TrackedBufferId::PoolDeviceRuntimePersistTable,
                             runtimePersistUsage_(),
                             runtimePersistCapacity_(),
                             slot.id,
                             encoded);

    slot.lastPersistMs = nowMs;
    slot.persistDirty = false;
    slot.persistImmediate = false;
    slot.hasPersistedMetrics = true;
    return true;
}

bool PoolDeviceModule::reconcilePeriodCountersFromClock_()
{
    PeriodKeys keys{};
    if (!currentPeriodKeys_(keys)) return false;

    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        PoolDeviceSlot& s = slots_[i];
        if (!s.used) continue;

        bool changed = false;
        if (s.dayKey == 0U) {
            s.dayKey = keys.day;
            changed = true;
        } else if (s.dayKey != keys.day) {
            s.runningMsDay = 0;
            s.unconfirmedMsDay = 0;
            s.injectedMlDay = 0.0f;
            s.dayKey = keys.day;
            changed = true;
        }
        if (s.weekKey == 0U) {
            s.weekKey = keys.week;
            changed = true;
        } else if (s.weekKey != keys.week) {
            s.runningMsWeek = 0;
            s.injectedMlWeek = 0.0f;
            s.weekKey = keys.week;
            changed = true;
        }
        if (s.monthKey == 0U) {
            s.monthKey = keys.month;
            changed = true;
        } else if (s.monthKey != keys.month) {
            s.runningMsMonth = 0;
            s.injectedMlMonth = 0.0f;
            s.monthKey = keys.month;
            changed = true;
        }

        if (changed) {
            s.forceMetricsCommit = true;
            s.persistDirty = true;
            s.persistImmediate = true;
        }
    }

    return true;
}

void PoolDeviceModule::resetDailyCounters_()
{
    PeriodKeys keys{};
    const bool hasKeys = currentPeriodKeys_(keys);
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        PoolDeviceSlot& s = slots_[i];
        if (!s.used) continue;
        s.runningMsDay = 0;
        s.unconfirmedMsDay = 0;
        s.injectedMlDay = 0.0f;
        if (hasKeys) s.dayKey = keys.day;
        s.forceMetricsCommit = true;
        s.persistDirty = true;
        s.persistImmediate = true;
    }
}

void PoolDeviceModule::resetWeeklyCounters_()
{
    PeriodKeys keys{};
    const bool hasKeys = currentPeriodKeys_(keys);
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        PoolDeviceSlot& s = slots_[i];
        if (!s.used) continue;
        s.runningMsWeek = 0;
        s.injectedMlWeek = 0.0f;
        if (hasKeys) s.weekKey = keys.week;
        s.forceMetricsCommit = true;
        s.persistDirty = true;
        s.persistImmediate = true;
    }
}

void PoolDeviceModule::resetMonthlyCounters_()
{
    PeriodKeys keys{};
    const bool hasKeys = currentPeriodKeys_(keys);
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        PoolDeviceSlot& s = slots_[i];
        if (!s.used) continue;
        s.runningMsMonth = 0;
        s.injectedMlMonth = 0.0f;
        if (hasKeys) s.monthKey = keys.month;
        s.forceMetricsCommit = true;
        s.persistDirty = true;
        s.persistImmediate = true;
    }
}

void PoolDeviceModule::tickDevices_(uint32_t nowMs, bool allowPersist)
{
    uint8_t pending = 0;
    bool reconcilePending = false;
    portENTER_CRITICAL(&resetMux_);
    pending = resetPendingMask_;
    resetPendingMask_ = 0;
    reconcilePending = periodReconcilePending_;
    periodReconcilePending_ = false;
    portEXIT_CRITICAL(&resetMux_);

    if (pending & RESET_PENDING_DAY) resetDailyCounters_();
    if (pending & RESET_PENDING_WEEK) resetWeeklyCounters_();
    if (pending & RESET_PENDING_MONTH) resetMonthlyCounters_();
    if (reconcilePending && !reconcilePeriodCountersFromClock_()) {
        requestPeriodReconcile_();
    }

    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        PoolDeviceSlot& s = slots_[i];
        if (!s.used) continue;
        if (runtimeReady_ && !s.runtimePublishable) continue;
        const bool wasActualOn = s.actualOn;
        const bool wasDesiredOn = s.desiredOn;
        bool metricsChanged = (pending != 0U) || s.forceMetricsCommit;
        s.forceMetricsCommit = false;

        if (s.lastTickMs == 0) s.lastTickMs = nowMs;
        const uint32_t deltaMs = (uint32_t)(nowMs - s.lastTickMs);
        s.lastTickMs = nowMs;

        if (s.def.tankCapacityMl <= 0.0f) {
            if (s.tankRemainingL != 0.0f) {
                s.tankRemainingL = 0.0f;
                metricsChanged = true;
            }
        } else if (s.tankRemainingL > VolumeUnits::millilitresToLitres(s.def.tankCapacityMl)) {
            s.tankRemainingL = VolumeUnits::millilitresToLitres(s.def.tankCapacityMl);
            metricsChanged = true;
        }

        const auto previous = s.feedback;
        if (poolRemoteControl(s.driverConfig.capabilities.kind) && s.def.maxUptimeDaySec > 0 &&
            !previous.observedValid && !maxUptimeReached_(s)) {
            s.unconfirmedMsDay += deltaMs;
            if (maxUptimeReached_(s) || nowMs - s.lastPersistMs >= RUNTIME_PERSIST_INTERVAL_MS)
                s.persistDirty = true;
        }
        const bool dependenciesReady = dependenciesSatisfied_(i, s.effective.running);
        const bool unsafeFeedback = poolFeedbackInhibitsRun(s.driverConfig.capabilities.kind, s.feedback);
        const bool waitingForBootDependencies = bootDependenciesPending_(i, nowMs, dependenciesReady, unsafeFeedback);
        s.interlockState = updatePoolInterlockState(s.interlockState, dependenciesReady,
            !waitingForBootDependencies && (s.desiredOn || s.effective.running || s.actualOn ||
                (s.overrideTimer.active() && s.overrideTimer.state(0).value)));
        s.blockReason = !s.def.enabled ? POOL_DEVICE_BLOCK_DISABLED :
            !s.driverReady ? POOL_DEVICE_BLOCK_UNBOUND :
            maxUptimeReached_(s) ? POOL_DEVICE_BLOCK_MAX_UPTIME :
            poolInterlockBlocked(s.interlockState) ? POOL_DEVICE_BLOCK_INTERLOCK : POOL_DEVICE_BLOCK_NONE;
        const bool serial = s.driverConfig.capabilities.kind == PoolControlKind::Rs485;
        if (s.driverConfig.serial.model == PoolSerialModel::Polytropic &&
            poolFlowProtectionActive(s.feedback.telemetry)) s.blockReason = POOL_DEVICE_BLOCK_NO_FLOW;
        if (s.blockReason != POOL_DEVICE_BLOCK_NONE || unsafeFeedback)
            s.desiredOn = s.desired.running = false;
        // Synchronize independently of running/automatic/override state. This
        // changes temperature only; all existing run interlocks still apply.
        syncConfigurationSetpoint_(i);
        PoolDeviceTarget effective = s.desired;
        const bool safe = dependenciesReady && s.blockReason == POOL_DEVICE_BLOCK_NONE &&
            !unsafeFeedback;
        bool refreshCountdown = false;
        effective.running = resolveOverride_(i, safe, uint64_t(esp_timer_get_time()) / 1000, refreshCountdown) && safe;
        if (writesEnabled_) {
            // Save the guided baseline, never the temporary override or delayed
            // hardware feedback. Safety stops are persisted by this same path.
            if (wasDesiredOn != s.desiredOn || !s.runStateSaveFailed || uint32_t(nowMs - s.runStateSaveAtMs) >= 5000U)
                persistRunning_(i, s.desiredOn);
            if (s.runStateSaveFailed && s.desiredOn) {
                effective.running = false;
                s.blockReason = POOL_DEVICE_BLOCK_IO_ERROR;
            }
        }
        if (s.driverReady) {
            if (s.retryExpiredCommand || !s.revision || effective.running != s.effective.running || effective.setpoint != s.effective.setpoint ||
                effective.mode != s.effective.mode) {
                const char* decisionReason = s.feedback.communicationLost
                    ? "communication_lost" : blockReasonStr_(s.blockReason);
                LOGI("Target slot=%u run=%u previous=%u desired=%u reason=%s device_error=%u comm_degraded=%u comm_lost=%u quality=%u observation_age_ms=%lu",
                     i, effective.running, s.effective.running, s.desiredOn,
                     decisionReason, s.feedback.error,
                     s.feedback.communicationDegraded ? 1U : 0U,
                     s.feedback.communicationLost ? 1U : 0U,
                     (unsigned)s.feedback.quality,
                     (unsigned long)(s.feedback.hasObservation ? nowMs - s.feedback.observedAtMs : UINT32_MAX));
                s.retryExpiredCommand = false;
                s.effective = effective;
                if (++s.revision == 0) ++s.revision;
                s.driver.get().applyTarget(effective, s.revision);
            }
            s.driver.get().tick(nowMs, writesEnabled_);
            s.feedback = s.driver.get().readState();
            if (serial && !s.rs485BootCommandConfirmed &&
                s.driverConfig.serial.hasFeedback && s.feedback.observedValid &&
                s.feedback.phase == PoolCommandPhase::Applied &&
                s.feedback.appliedRevision == s.revision &&
                s.effective.running == s.desired.running &&
                s.effective.setpoint == s.desired.setpoint &&
                s.effective.mode == s.desired.mode) {
                s.rs485BootCommandConfirmed = true;
                LOGI("RS485 startup command confirmed slot=%u revision=%lu run=%u",
                     (unsigned)i, (unsigned long)s.revision,
                     s.desired.running ? 1U : 0U);
            }
            adoptSerialFeedback_(i, nowMs);
            if (s.feedback.error && !s.feedback.communicationDegraded && s.blockReason == POOL_DEVICE_BLOCK_NONE) s.blockReason = POOL_DEVICE_BLOCK_IO_ERROR;
        }
        if (s.driverReady && s.driverConfig.mirror) {
            const bool allowed = safe && writesEnabled_ && s.blockReason == POOL_DEVICE_BLOCK_NONE &&
                !poolFlowProtectionActive(s.feedback.telemetry);
            const bool on = poolEquipmentMirrorOn(s.driverConfig.capabilities.kind, s.feedback,
                s.rs485BootCommandConfirmed, allowed);
            const IoId output = IO_ID_DO_BASE + i;
            uint8_t level = 0;
            const bool known = ioSvc_->readDigital &&
                ioSvc_->readDigital(ioSvc_->ctx, output, &level, nullptr, nullptr) == IO_OK;
            if ((!known || bool(level) != on) &&
                ioSvc_->writeDigital(ioSvc_->ctx, output, on, nowMs, i + 1) != IO_OK) {
                s.blockReason = POOL_DEVICE_BLOCK_IO_ERROR;
                ioSvc_->writeDigital(ioSvc_->ctx, output, false, nowMs, i + 1);
            }
        }
        if (dataStore_) SerialEquipmentValues::publish(dataStore_->values, i, s.driverConfig,
            s.desired, s.feedback, s.def.enabled && s.driverReady,
            nowMs, uint64_t(esp_timer_get_time()) / 1000ULL);
        s.actualOn = s.feedback.observedValid && s.feedback.observed.running;
        if (s.feedback.observedValid && (s.actualOn != wasActualOn || !previous.observedValid) && serial)
            LOGI("Readback slot=%u confirmed_run=%u requested_run=%u revision=%lu", i,
                 s.actualOn, s.effective.running, (unsigned long)s.revision);
        if (s.actualOn != wasActualOn || s.actualOnSinceMs == 0U) {
            s.actualOnSinceMs = nowMs;
        }
        if (wasActualOn && deltaMs > 0) {
            s.runningMsDay += deltaMs;
            s.runningMsWeek += deltaMs;
            s.runningMsMonth += deltaMs;
            s.runningMsTotal += deltaMs;

            // Convert L/h to ml/ms for injected volume accumulation.
            const float flowLph = poolBinaryControl(s.driverConfig.capabilities.kind)
                ? s.def.flowLPerHour : poolCalibratedFlow(s.driverConfig, previous.observed.setpoint);
            const float flowPerMs = isfinite(flowLph) ? flowLph / 3600.0f : 0.0f;
            const float injectedDelta = flowPerMs * (float)deltaMs;
            if (injectedDelta > 0.0f) {
                s.injectedMlDay += injectedDelta;
                s.injectedMlWeek += injectedDelta;
                s.injectedMlMonth += injectedDelta;
                s.injectedMlTotal += injectedDelta;

                if (s.def.tankCapacityMl > 0.0f) {
                    s.tankRemainingL -= VolumeUnits::millilitresToLitres(injectedDelta);
                    if (s.tankRemainingL < 0.0f) s.tankRemainingL = 0.0f;
                }
            }
            if ((uint32_t)(nowMs - s.lastRuntimeCommitMs) >= 1000U) {
                metricsChanged = true;
            }
        }
        if (wasActualOn && !s.actualOn) {
            metricsChanged = true;
            s.persistImmediate = true;
        }

        if (metricsChanged) {
            s.metricsTsMs = nowMs;
            s.lastRuntimeCommitMs = nowMs;
            s.persistDirty = true;
        }

        if (dataStore_) {
            commitRuntimeState_(i, nowMs, refreshCountdown);

            if (metricsChanged) {
                PoolDeviceRuntimeMetricsEntry rtMetrics{};
                rtMetrics.valid = true;
                rtMetrics.runningSecDay = toSeconds_(s.runningMsDay);
                rtMetrics.runningSecWeek = toSeconds_(s.runningMsWeek);
                rtMetrics.runningSecMonth = toSeconds_(s.runningMsMonth);
                rtMetrics.runningSecTotal = toSeconds_(s.runningMsTotal);
                rtMetrics.injectedMlDay = s.injectedMlDay;
                rtMetrics.injectedMlWeek = s.injectedMlWeek;
                rtMetrics.injectedMlMonth = s.injectedMlMonth;
                rtMetrics.injectedMlTotal = s.injectedMlTotal;
                rtMetrics.tsMs = s.metricsTsMs;
                (void)setPoolDeviceRuntimeMetrics(*dataStore_, i, rtMetrics);
            }
        }

        if (dataStore_ && (metricsChanged || s.lastEquipmentPublishMs == 0 ||
                          uint32_t(nowMs - s.lastEquipmentPublishMs) >= 1000U)) {
            InternalAnalogSources::publishTank(dataStore_->values, i, s.tankRemainingL,
                VolumeUnits::millilitresToLitres(s.def.tankCapacityMl), s.def.enabled && s.runtimePublishable && s.driverReady &&
                    !s.feedback.error && s.feedback.quality != PoolFeedbackQuality::Stale,
                uint64_t(esp_timer_get_time()) / 1000ULL);
            PoolDeviceValues::publishUptime(dataStore_->values, i, s.runningMsDay,
                s.def.enabled && s.runtimePublishable && s.driverReady &&
                    !s.feedback.error && s.feedback.quality != PoolFeedbackQuality::Stale,
                uint64_t(esp_timer_get_time()) / 1000ULL);
            const uint64_t stamp = uint64_t(esp_timer_get_time()) / 1000ULL;
            const bool available = s.def.enabled && s.runtimePublishable;
            auto emit = [&](EquipmentMetric metric, ValueNumber value, bool valid) {
                dataStore_->values.write(SerialEquipmentValues::id(i, metric), value, stamp,
                    valid ? ValueQuality::Valid : ValueQuality::Invalid);
            };
            auto flag = [&](EquipmentMetric metric, bool state, bool valid) {
                ValueNumber value{}; value.b = state; emit(metric, value, valid);
            };
            auto number = [&](EquipmentMetric metric, float n) {
                ValueNumber value{}; value.f = n; emit(metric, value, available);
            };
            if (s.driverConfig.capabilities.kind != PoolControlKind::Rs485)
                flag(EquipmentMetric::Running, s.actualOn, available && s.feedback.observedValid);
            flag(EquipmentMetric::Desired, s.desiredOn, s.def.enabled);
            flag(EquipmentMetric::Forced, s.control.mode == ActuatorControlMode::Forced, s.def.enabled);
            number(EquipmentMetric::UptimeWeekS, s.runningMsWeek / 1000ULL);
            number(EquipmentMetric::UptimeMonthS, s.runningMsMonth / 1000ULL);
            number(EquipmentMetric::UptimeTotalS, s.runningMsTotal / 1000ULL);
            number(EquipmentMetric::InterlockState, uint8_t(s.interlockState));
            number(EquipmentMetric::Block, s.blockReason);
            flag(EquipmentMetric::DriverReady, s.driverReady, s.def.enabled);
            flag(EquipmentMetric::DriverError, s.driverError[0] != 0 || s.feedback.error, s.def.enabled);
            flag(EquipmentMetric::CommunicationDegraded, s.feedback.communicationDegraded, s.def.enabled);
            number(EquipmentMetric::Quality, uint8_t(s.feedback.quality));
            s.lastEquipmentPublishMs = nowMs;
        }

        bool shouldPersist = false;
        if (s.persistDirty) {
            if (s.persistImmediate) {
                shouldPersist = true;
            } else if (!s.actualOn) {
                shouldPersist = true;
            } else if ((uint32_t)(nowMs - s.lastPersistMs) >= RUNTIME_PERSIST_INTERVAL_MS) {
                shouldPersist = true;
            }
        }
        if (allowPersist && shouldPersist) {
            (void)persistMetrics_(i, s, nowMs);
        }
    }
}

void PoolDeviceModule::setDependencyRefusal_(PoolRefusalDetail* why, PoolRefusal reason, uint8_t parent) const
{
    if (!why) return;
    const auto& s = slots_[parent];
    why->reason = reason;
    why->parent = parent;
    snprintf(why->device, sizeof(why->device), "%s", s.def.label[0] ? s.def.label : (s.id ? s.id : ""));
}

bool PoolDeviceModule::dependenciesSatisfied_(uint8_t slotIdx, bool continuing, PoolRefusalDetail* why) const
{
    if (slotIdx >= POOL_DEVICE_MAX) return false;
    const PoolDeviceSlot& s = slots_[slotIdx];
    if (!s.used) return false;
    const bool heater = poolSerialHeatPump(s.driverConfig.serial.model);
    const bool continuingHeat = continuing && heater && s.feedback.hasObservation &&
        s.feedback.appliedValid && s.feedback.applied.running && s.feedback.observed.running;
    const uint32_t now = millis();
    if (s.def.dependsOnMask == 0) {
        const bool permitted = !heater || poolLocalFlowPermitsHeat(s.driverConfig, s.feedback, continuingHeat, now);
        if (!permitted && why) why->reason = PoolRefusal::HeaterNoFlow;
        return permitted;
    }
    const uint32_t validMask = (1UL << POOL_DEVICE_MAX) - 1UL;
    const auto invalid = [why] {
        if (why) why->reason = PoolRefusal::DependencyInvalid;
        return false;
    };
    if (s.def.dependsOnMask & ~validMask) return invalid();
    uint32_t reachable = s.def.dependsOnMask;
    for (uint8_t pass = 0; pass < POOL_DEVICE_MAX; ++pass) {
        if (reachable & (uint32_t(1U) << slotIdx)) return invalid();
        uint32_t expanded = reachable;
        for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i)
            if (reachable & (uint32_t(1U) << i)) expanded |= slots_[i].def.dependsOnMask;
        if (expanded == reachable) break;
        reachable = expanded;
    }

    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        if ((s.def.dependsOnMask & (1u << i)) == 0) continue;
        if (i == slotIdx) continue;
        const PoolDeviceSlot& dep = slots_[i];
        PoolRefusal reason = PoolRefusal::None;
        if (!dep.used || !dep.def.enabled) reason = PoolRefusal::DependencyDisabled;
        else if (!dep.driverReady || dep.blockReason != POOL_DEVICE_BLOCK_NONE) reason = PoolRefusal::DependencyBlocked;
        else switch (poolDependencyState(s.driverConfig, dep.feedback, dep.effective.running, continuingHeat, now, i)) {
            case PoolDependencyState::Ready: continue;
            case PoolDependencyState::Off: reason = PoolRefusal::DependencyOff; break;
            case PoolDependencyState::Slow: reason = PoolRefusal::DependencySlow; break;
            case PoolDependencyState::Fault: reason = PoolRefusal::DependencyFault; break;
            case PoolDependencyState::Unconfirmed: reason = PoolRefusal::DependencyUnconfirmed; break;
        }
        setDependencyRefusal_(why, reason, i);
        return false;
    }
    return true;
}

void PoolDeviceModule::logStartInterlock_(uint8_t slotIdx, uint8_t reason) const
{
    if (slotIdx >= POOL_DEVICE_MAX) return;
    const PoolDeviceSlot& s = slots_[slotIdx];
    if (!s.used) return;

    LOGW("PoolDev start blk sl=%u id=%s rsn=%u(%s) dep=0x%02X en=%u a=%u d=%u dayS=%lu maxS=%ld",
         (unsigned)slotIdx,
         s.id,
         (unsigned)reason,
         blockReasonStr_(reason),
         (unsigned)s.def.dependsOnMask,
         s.def.enabled ? 1U : 0U,
         s.actualOn ? 1U : 0U,
         s.desiredOn ? 1U : 0U,
         (unsigned long)toSeconds_(s.runningMsDay),
         (long)s.def.maxUptimeDaySec);

    if (reason != POOL_DEVICE_BLOCK_INTERLOCK) return;

    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        if ((s.def.dependsOnMask & (1u << i)) == 0) continue;
        if (i == slotIdx) continue;
        const PoolDeviceSlot& dep = slots_[i];
        LOGW("PoolDev dep sl=%u used=%u id=%s en=%u a=%u d=%u blk=%u(%s)",
             (unsigned)i,
             dep.used ? 1U : 0U,
             dep.id,
             dep.def.enabled ? 1U : 0U,
             dep.actualOn ? 1U : 0U,
             dep.desiredOn ? 1U : 0U,
             (unsigned)dep.blockReason,
             blockReasonStr_(dep.blockReason));
    }
}

bool PoolDeviceModule::maxUptimeReached_(const PoolDeviceSlot& slot)
{
    if (slot.def.maxUptimeDaySec <= 0) return false;
    const uint64_t limitMs = (uint64_t)(uint32_t)slot.def.maxUptimeDaySec * 1000ULL;
    return slot.runningMsDay >= limitMs || slot.unconfirmedMsDay >= limitMs - slot.runningMsDay;
}

uint32_t PoolDeviceModule::toSeconds_(uint64_t ms)
{
    const uint64_t sec = ms / 1000ULL;
    return (sec > 0xFFFFFFFFULL) ? 0xFFFFFFFFUL : (uint32_t)sec;
}
