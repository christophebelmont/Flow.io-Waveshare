/**
 * @file PoolDeviceRuntime.cpp
 * @brief Runtime snapshots, config publications and runtime bootstrap helpers.
 */

#include "PoolDeviceModule.h"
#include "Core/Values/VolumeUnits.h"
#include "Core/Values/InternalAnalogSources.h"
#include "Core/Values/ValueFormat.h"
#include "Core/ErrorCodes.h"
#include "Core/SystemLimits.h"
#include "Domain/Pool/PoolIds.h"
#include "Domain/Pool/PoolDeviceSlots.h"
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::PoolDeviceModule)
#include "Core/ModuleLog.h"
#include "Modules/PoolDeviceModule/PoolDeviceRuntime.h"
#include <Arduino.h>
#include <math.h>
#include <string.h>
#include "Core/SpiRamJsonDocument.h"
#include "Core/SpiRamObject.h"
#include "Drivers/PoolTelemetryJson.h"

namespace {
static constexpr const char* kPoolDeviceCfgTopicBase = "cfg/pdm";

bool isFiniteNonNegative_(float value)
{
    return isfinite(value) && value >= 0.0f;
}
} // namespace

bool PoolDeviceModule::defineDevice(const PoolDeviceDefinition& def)
{
    if (!ensureStorage_()) return false;
    if (!lockState_()) return false;
    if (def.slot >= POOL_DEVICE_MAX) {
        LOGW("Pool device definition missing explicit valid slot");
        unlockState_();
        return false;
    }

    PoolDeviceSlot& s = slots_[def.slot];
    if (s.used) {
        LOGW("Pool device slot %u already defined", (unsigned)def.slot);
        unlockState_();
        return false;
    }

    s.used = true;
    s.id = PoolDeviceSlots::kSlots[def.slot].id;
    s.def = def;

    if (s.def.label[0] == '\0') {
        strncpy(s.def.label, s.id, sizeof(s.def.label) - 1);
        s.def.label[sizeof(s.def.label) - 1] = '\0';
    }
    s.driverConfig = def.control;
    if (!serializePoolDriverConfig(def.control, s.driverJson, sizeof(s.driverJson))) {
        LOGW("Pool device %s has invalid default control configuration", s.id);
        s.used = false; unlockState_(); return false;
    }
    s.ioId = def.control.capabilities.kind == PoolControlKind::Relay ? def.control.outputs[0] : IO_ID_INVALID;
    if (s.def.maxUptimeDaySec < 0) {
        s.def.maxUptimeDaySec = 0;
    }
    s.desiredOn = false;
    s.actualOn = false;
    s.blockReason = POOL_DEVICE_BLOCK_NONE;
    s.runtimePublishable = false;

    if (s.def.tankCapacityMl > 0.0f) {
        float initial = (s.def.tankInitialMl > 0.0f) ? s.def.tankInitialMl : s.def.tankCapacityMl;
        if (initial > s.def.tankCapacityMl) initial = s.def.tankCapacityMl;
        if (initial < 0.0f) initial = 0.0f;
        s.tankRemainingL = VolumeUnits::millilitresToLitres(initial);
    } else {
        s.tankRemainingL = 0.0f;
    }
    s.dayKey = 0;
    s.weekKey = 0;
    s.monthKey = 0;
    s.hasPersistedMetrics = false;
    s.persistDirty = false;
    s.persistImmediate = false;

    unlockState_();
    return true;
}

const char* PoolDeviceModule::deviceLabel(uint8_t idx) const
{
    if (idx >= POOL_DEVICE_MAX) return nullptr;
    const PoolDeviceSlot& s = slots_[idx];
    if (!s.used) return nullptr;
    return (s.def.label[0] != '\0') ? s.def.label : s.id;
}

const char* PoolDeviceModule::blockReasonStr_(uint8_t reason)
{
    if (reason == POOL_DEVICE_BLOCK_DISABLED) return "disabled";
    if (reason == POOL_DEVICE_BLOCK_INTERLOCK) return "interlock";
    if (reason == POOL_DEVICE_BLOCK_IO_ERROR) return "io_error";
    if (reason == POOL_DEVICE_BLOCK_MAX_UPTIME) return "max_uptime";
    if (reason == POOL_DEVICE_BLOCK_UNBOUND) return "unbound";
    if (reason == POOL_DEVICE_BLOCK_NO_FLOW) return "no_flow";
    if (reason == POOL_DEVICE_BLOCK_IO_DISABLED) return "io_disabled";
    return "none";
}

uint16_t PoolDeviceModule::runtimeSnapshotCount() const
{
    return (uint8_t)(2U + activeCount_() * 2U);
}

bool PoolDeviceModule::writeRuntimeUiValue(uint8_t valueId, IRuntimeUiWriter& writer) const
{
    if (!dataStore_) return writer.writeUnavailable(makeRuntimeUiId(moduleId(), valueId));

    if (valueId == RuntimeUiDeviceCount) {
        return writer.writeU32(makeRuntimeUiId(moduleId(), valueId), poolDeviceRuntimeCount(*dataStore_));
    }

    uint8_t slotIdx = 0xFF;
    switch (valueId) {
        case RuntimeUiFiltrationOn:
            slotIdx = PoolIds::DeviceFiltrationPump;
            break;
        case RuntimeUiPhPumpOn:
            slotIdx = PoolIds::DevicePhPump;
            break;
        case RuntimeUiChlorinePumpOn:
            slotIdx = PoolIds::DeviceChlorinePump;
            break;
        case RuntimeUiRobotOn:
            slotIdx = PoolIds::DeviceRobot;
            break;
        default:
            return false;
    }

    const RuntimeUiId runtimeId = makeRuntimeUiId(moduleId(), valueId);
    PoolDeviceRuntimeStateEntry state{};
    if (!poolDeviceRuntimeState(*dataStore_, slotIdx, state) || !state.feedback.observedValid) {
        return writer.writeUnavailable(runtimeId);
    }
    return writer.writeBool(runtimeId, state.actualOn);
}

bool PoolDeviceModule::snapshotRouteFromIndex_(uint8_t snapshotIdx, uint8_t& slotIdxOut, bool& metricsOut) const
{
    if (snapshotIdx < 2) return false;
    snapshotIdx -= 2;
    if (!lockState_()) return false;
    uint8_t seen = 0;
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        if (!slots_[i].used) continue;
        if (seen == snapshotIdx) {
            slotIdxOut = i;
            metricsOut = false;
            unlockState_();
            return true;
        }
        ++seen;
        if (seen == snapshotIdx) {
            slotIdxOut = i;
            metricsOut = true;
            unlockState_();
            return true;
        }
        ++seen;
    }
    unlockState_();
    return false;
}

bool PoolDeviceModule::slotRuntimePublishable_(uint8_t slotIdx) const
{
    if (!lockState_()) return false;
    if (slotIdx >= POOL_DEVICE_MAX) {
        unlockState_();
        return false;
    }
    const PoolDeviceSlot& s = slots_[slotIdx];
    const bool out = s.used && (runtimeReady_ ? s.runtimePublishable : true);
    unlockState_();
    return out;
}

bool PoolDeviceModule::buildStateSnapshot_(uint8_t slotIdx, char* out, size_t len, uint32_t& maxTsOut) const
{
    if (!out || len == 0) return false;
    if (!dataStore_) return false;
    if (slotIdx >= POOL_DEVICE_MAX) return false;
    if (!lockState_()) return false;
    if (!slotRuntimePublishable_(slotIdx)) {
        unlockState_();
        return false;
    }

    PoolDeviceRuntimeStateEntry entry{};
    if (!poolDeviceRuntimeState(*dataStore_, slotIdx, entry)) {
        unlockState_();
        return false;
    }

    const auto& s = slots_[slotIdx];
    SpiRamJsonDocument doc(4096);
    doc["id"] = s.id;
    doc["name"] = s.def.label;
    doc["enabled"] = entry.enabled;
    doc["desired"] = entry.desiredOn;
    writeActuatorControlJson(doc, entry.control);
    doc["forced"] = entry.control.mode == ActuatorControlMode::Forced;
    PoolDeviceRuntimeMetricsEntry metrics{};
    if (poolDeviceRuntimeMetrics(*dataStore_, slotIdx, metrics)) {
        doc["uptime_day_s"] = metrics.runningSecDay;
        doc["uptime_week_s"] = metrics.runningSecWeek;
        doc["uptime_month_s"] = metrics.runningSecMonth;
        doc["uptime_total_s"] = metrics.runningSecTotal;
    }
    if (entry.feedback.observedValid) doc["on"] = entry.actualOn;
    else doc["on"] = nullptr;
    doc["block"] = blockReasonStr_(entry.blockReason);
    doc["interlock_state"] = static_cast<uint8_t>(entry.interlockState);
    doc["driver_ready"] = s.driverReady;
    doc["driver_error"] = s.driverError;
    doc["kind"] = uint8_t(s.driverConfig.capabilities.kind);
    doc["unit"] = uint8_t(s.driverConfig.capabilities.unit);
    doc["minimum"] = s.driverConfig.capabilities.minimum;
    doc["maximum"] = s.driverConfig.capabilities.maximum;
    doc["startup"] = s.driverConfig.capabilities.startup;
    auto steps = doc.createNestedArray("steps");
    for (uint8_t i = 0; i < s.driverConfig.capabilities.stepCount; ++i) steps.add(s.driverConfig.capabilities.steps[i]);
    doc["setpoint"] = s.desired.setpoint;
    doc["mode"] = s.desired.mode;
    if (s.driverConfig.serial.modes.count) {
        auto modes = doc.createNestedArray("modes");
        for (uint8_t i = 0; i < s.driverConfig.serial.modes.count; ++i) modes.add(s.driverConfig.serial.modes.options[i].label);
    }
    auto effective = doc.createNestedObject("effective");
    effective["on"] = s.effective.running; effective["setpoint"] = s.effective.setpoint;
    effective["mode"] = s.effective.mode;
    const auto& f = s.feedback;
    auto applied = doc.createNestedObject("applied");
    applied["valid"] = f.appliedValid; applied["on"] = f.applied.running;
    applied["setpoint"] = f.applied.setpoint; applied["revision"] = f.appliedRevision;
    applied["mode"] = f.applied.mode;
    auto observed = doc.createNestedObject("observed");
    observed["valid"] = f.observedValid; observed["on"] = f.observed.running;
    observed["setpoint"] = f.observed.setpoint; observed["ts"] = f.observedAtMs;
    doc["quality"] = uint8_t(f.quality); doc["phase"] = uint8_t(f.phase);
    doc["communication_degraded"] = f.communicationDegraded;
    doc["communication_fresh"] = f.communicationFresh;
    doc["communication_lost"] = f.communicationLost;
    doc["online"] = f.online; doc["error"] = f.error;
    doc["device_faults"] = f.deviceFaults;
    writePoolTelemetryJson(doc.as<JsonObject>(), s.driverConfig.serial.telemetryProfile, f.telemetry);
    doc["ts"] = entry.tsMs;
    if (doc.overflowed() || measureJson(doc) >= len) { unlockState_(); return false; }
    serializeJson(doc, out, len);

    maxTsOut = entry.sequence;
    unlockState_();
    return true;
}

bool PoolDeviceModule::buildMetricsSnapshot_(uint8_t slotIdx, char* out, size_t len, uint32_t& maxTsOut) const
{
    if (!out || len == 0) return false;
    if (!dataStore_) return false;
    if (slotIdx >= POOL_DEVICE_MAX) return false;
    if (!lockState_()) return false;
    if (!slotRuntimePublishable_(slotIdx)) {
        unlockState_();
        return false;
    }

    PoolDeviceRuntimeMetricsEntry entry{};
    if (!poolDeviceRuntimeMetrics(*dataStore_, slotIdx, entry)) {
        unlockState_();
        return false;
    }

    char label[sizeof(PoolDeviceDefinition::label)] = {0};
    const PoolDeviceSlot& s = slots_[slotIdx];
    snprintf(label, sizeof(label), "%s", (s.def.label[0] != '\0') ? s.def.label : (s.id ? s.id : "pd"));
    const int wrote = snprintf(
        out, len,
        "{\"id\":\"pd%u\",\"name\":\"%s\","
        "\"running\":{\"day_s\":%lu,\"week_s\":%lu,\"month_s\":%lu,\"total_s\":%lu},"
        "\"injected\":{\"day_ml\":%.3f,\"week_ml\":%.3f,\"month_ml\":%.3f,\"total_ml\":%.3f},"
        "\"ts\":%lu}",
        (unsigned)slotIdx,
        label[0] ? label : "pd",
        (unsigned long)entry.runningSecDay,
        (unsigned long)entry.runningSecWeek,
        (unsigned long)entry.runningSecMonth,
        (unsigned long)entry.runningSecTotal,
        (double)entry.injectedMlDay,
        (double)entry.injectedMlWeek,
        (double)entry.injectedMlMonth,
        (double)entry.injectedMlTotal,
        (unsigned long)entry.tsMs
    );
    if (wrote < 0 || (size_t)wrote >= len) {
        unlockState_();
        return false;
    }

    maxTsOut = (entry.tsMs == 0U) ? 1U : entry.tsMs;
    unlockState_();
    return true;
}

const char* PoolDeviceModule::runtimeSnapshotSuffix(uint16_t idx) const
{
    if (idx < 2) return idx == 0 ? "rt/pdm/override/selected" : "rt/pdm/override/all";
    uint8_t slotIdx = 0xFF;
    bool metrics = false;
    if (!snapshotRouteFromIndex_(idx, slotIdx, metrics)) return nullptr;
    if (!slotRuntimePublishable_(slotIdx)) return nullptr;

    static char suffix[32];
    if (metrics) {
        snprintf(suffix, sizeof(suffix), "rt/pdm/metrics/pd%u", (unsigned)slotIdx);
    } else {
        snprintf(suffix, sizeof(suffix), "rt/pdm/state/pd%u", (unsigned)slotIdx);
    }
    return suffix;
}

RuntimeRouteClass PoolDeviceModule::runtimeSnapshotClass(uint16_t idx) const
{
    if (idx < 2) return RuntimeRouteClass::ActuatorImmediate;
    uint8_t slotIdx = 0xFF;
    bool metrics = false;
    if (!snapshotRouteFromIndex_(idx, slotIdx, metrics)) {
        return RuntimeRouteClass::NumericThrottled;
    }
    if (!slotRuntimePublishable_(slotIdx)) {
        return RuntimeRouteClass::NumericThrottled;
    }
    return metrics ? RuntimeRouteClass::NumericThrottled : RuntimeRouteClass::ActuatorImmediate;
}

uint32_t PoolDeviceModule::runtimeSnapshotRefreshMs(uint16_t idx) const
{
    if (idx < 2) return 0;
    uint8_t slotIdx = 0xFF;
    bool metrics = false;
    return snapshotRouteFromIndex_(idx, slotIdx, metrics) && !metrics
        ? Limits::Mqtt::Timing::ActuatorRefreshMs : 0;
}

bool PoolDeviceModule::runtimeSnapshotAffectsKey(uint16_t idx, DataKey key) const
{
    if (idx < 2) {
        return key == DataKeys::PoolDeviceOverrides || (idx == 0 && key == DataKeys::PoolDeviceOverrideDuration) ||
               (key >= DataKeys::PoolDeviceOverrideBase && key < DataKeys::PoolDeviceOverrideEndExclusive);
    }
    // Reject unrelated events before taking the device mutex or scanning slots.
    if (key < DATAKEY_POOL_DEVICE_STATE_BASE ||
        key >= DATAKEY_POOL_DEVICE_METRICS_BASE + POOL_DEVICE_MAX) return false;
    uint8_t slotIdx = 0xFF;
    bool metrics = false;
    if (!snapshotRouteFromIndex_(idx, slotIdx, metrics)) return false;

    const DataKey expected = metrics
        ? (DataKey)(DATAKEY_POOL_DEVICE_METRICS_BASE + slotIdx)
        : (DataKey)(DATAKEY_POOL_DEVICE_STATE_BASE + slotIdx);
    return key == expected && slotRuntimePublishable_(slotIdx);
}

bool PoolDeviceModule::buildRuntimeSnapshot(uint16_t idx, char* out, size_t len, uint32_t& maxTsOut) const
{
    if (idx < 2) return buildOverrideSnapshot_(idx == 1, out, len, maxTsOut);
    uint8_t slotIdx = 0xFF;
    bool metrics = false;
    if (!snapshotRouteFromIndex_(idx, slotIdx, metrics)) return false;
    return metrics
        ? buildMetricsSnapshot_(slotIdx, out, len, maxTsOut)
        : buildStateSnapshot_(slotIdx, out, len, maxTsOut);
}

bool PoolDeviceModule::validateSpeedConfiguration_(const ConfigCandidate& candidate) const
{
    struct CandidateDriver { char json[POOL_DRIVER_CONFIG_BYTES]; PoolDriverConfig config; };
    SpiRamPtr<CandidateDriver> driver;
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        const auto& s = slots_[i];
        if (!s.used || !candidate.contains(cfgRequestedRpmVar_[i])) continue;
        float rpm;
        if (!candidate.read(cfgRequestedRpmVar_[i], s.requestedRpm, rpm) || rpm < 0 || rpm > 65535)
            return false;
        // The output form sends every field. A stored speed left untouched is not a
        // new request: after a model change, the next boot replaces it if needed.
        if (rpm == s.requestedRpm) continue;
        if (!driver) driver = makeSpiRamObject<CandidateDriver>();
        if (!driver || !candidate.read(cfgDriverVar_[i], s.driverJson, driver->json) ||
            !parsePoolDriverConfig(driver->json, driver->config, nullptr, 0)) return false;
        if (poolPersistsRequestedSpeed(driver->config) &&
            !validatePoolTarget(driver->config, {false, rpm}))
            return false;
    }
    return true;
}

bool PoolDeviceModule::restoreRequestedSpeed_(uint8_t slot)
{
    auto& s = slots_[slot];
    if (!poolPersistsRequestedSpeed(s.driverConfig)) return true;
    bool stored = false;
    if (!cfgStore_ || !cfgStore_->persistentKeyExists(s.requestedRpmKey, stored)) return false;
    if (stored && validatePoolTarget(s.driverConfig, {false, s.requestedRpm})) return true;
    // First upgrade, or a changed driver range: use the profile's valid default.
    // The observed RPM (including the startup speed) must never become the target.
    if (stored) LOGW("PoolDevice slot=%u stored speed incompatible with driver; restoring profile default", slot);
    const float initial = s.driverConfig.capabilities.startup;
    return s.requestedRpm == initial ? cfgStore_->persistRegisteredValue(&s.requestedRpm)
        : cfgStore_->set(cfgRequestedRpmVar_[slot], initial);
}

void PoolDeviceModule::commitRuntimeState_(uint8_t slot, uint32_t nowMs, bool refreshCountdown)
{
    auto& s = slots_[slot];
    PoolDeviceRuntimeStateEntry state{};
    state.valid = true;
    state.control = s.control;
    state.enabled = s.def.enabled;
    state.desiredOn = s.desiredOn;
    state.actualOn = s.actualOn;
    state.type = s.def.type;
    state.blockReason = s.blockReason;
    state.interlockState = s.interlockState;
    state.tsMs = nowMs;
    state.actualOnSinceMs = s.actualOnSinceMs;
    state.desiredSetpoint = s.desired.setpoint;
    state.effectiveOn = s.effective.running;
    state.effectiveSetpoint = s.effective.setpoint;
    state.feedback = s.feedback;
    if (setPoolDeviceRuntimeState(*dataStore_, slot, state, refreshCountdown)) s.stateTsMs = nowMs;
}

bool PoolDeviceModule::configureRuntime_()
{
    if (runtimeReady_) return true;
    if (!ioSvc_) return false;

    const uint32_t now = millis();
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        PoolDeviceSlot& s = slots_[i];
        if (!s.used) continue;

        s.driverReady = configureDriver_(i);
        s.runtimePublishable = true;
        s.feedback = s.driverReady ? s.driver.get().readState() : PoolDeviceFeedback{};
        s.actualOn = s.feedback.observedValid && s.feedback.observed.running;
        s.interlockState = PoolInterlockState::Ready;
        // Equipment policy owns the guided demand, independently of feedback
        // availability or the physical output's boot policy.
        const bool bootRunning = restoreRunning_(i);
        s.desired = {s.overrideRestored ? s.overrideBaseline : bootRunning,
                     s.driverConfig.capabilities.startup};
        s.bootResumePending = s.desired.running;
        syncConfigurationSetpoint_(i);
        s.desiredOn = s.desired.running;
        s.effective = s.desired;
        s.blockReason = s.driverReady ? POOL_DEVICE_BLOCK_NONE : POOL_DEVICE_BLOCK_UNBOUND;

        if (s.def.tankCapacityMl <= 0.0f) {
            s.tankRemainingL = 0.0f;
        } else if (!s.hasPersistedMetrics) {
            float initial = (s.def.tankInitialMl > 0.0f) ? s.def.tankInitialMl : s.def.tankCapacityMl;
            if (initial > s.def.tankCapacityMl) initial = s.def.tankCapacityMl;
            if (initial < 0.0f) initial = 0.0f;
            s.tankRemainingL = VolumeUnits::millilitresToLitres(initial);
        } else {
            if (!isFiniteNonNegative_(s.tankRemainingL)) s.tankRemainingL = 0.0f;
            if (s.tankRemainingL > VolumeUnits::millilitresToLitres(s.def.tankCapacityMl)) s.tankRemainingL = VolumeUnits::millilitresToLitres(s.def.tankCapacityMl);
        }

        s.lastTickMs = now;
        s.stateTsMs = now;
        s.actualOnSinceMs = now;
        s.metricsTsMs = now;
        s.lastRuntimeCommitMs = now;
        s.lastPersistMs = now;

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
        if (dataStore_ && s.runtimePublishable) {
            commitRuntimeState_(i, now);
            (void)setPoolDeviceRuntimeMetrics(*dataStore_, i, rtMetrics);
        }
    }

    // The RS485 line selected by each driver is fixed for this runtime.
    // Publish immutable, per-device snapshots once all driver setup has
    // finished, so external Modbus TCP requests do not contend with direct
    // Polytropic/AquaGem polling or runtime MQTT JSON snapshots.
    // Configuration changes to driver serial settings take effect on reboot.
    if (serialProfileSnapshots_) {
        for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
            const PoolDeviceSlot& s = slots_[i];
            SerialProfileSnapshot& snap = serialProfileSnapshots_[i];
            const bool valid = s.used && s.def.enabled && s.driverReady &&
                s.driverConfig.capabilities.kind == PoolControlKind::Rs485;
            if (valid) {
                snap.line = s.driverConfig.serial.line;
                snap.slaveAddress = s.driverConfig.serial.address;
            }
            // Publish last: readers never observe a partially copied profile.
            __atomic_store_n(&snap.state, valid ? uint8_t(1U) : uint8_t(2U),
                             __ATOMIC_RELEASE);
        }
    }
    runtimeReady_ = true;
    return true;
}

MqttBuildResult PoolDeviceModule::buildCfgBasePdmStatic_(void* ctx, uint16_t, MqttBuildContext& buildCtx)
{
    PoolDeviceModule* self = static_cast<PoolDeviceModule*>(ctx);
    return self ? self->buildCfgBasePdm_(buildCtx) : MqttBuildResult::PermanentError;
}

MqttBuildResult PoolDeviceModule::buildCfgBasePdm_(MqttBuildContext& buildCtx)
{
    if (!cfgStore_) return MqttBuildResult::RetryLater;
    if (!buildCtx.topic || buildCtx.topicCapacity == 0U || !buildCtx.payload || buildCtx.payloadCapacity == 0U) {
        return MqttBuildResult::PermanentError;
    }
    if (!mqttSvc_ || !mqttSvc_->formatTopic) return MqttBuildResult::RetryLater;

    char relativeTopic[Limits::Mqtt::Buffers::DynamicTopic] = {0};
    size_t topicLen = 0U;
    if (!MqttConfigRouteProducer::buildRelativeTopic(relativeTopic,
                                                     sizeof(relativeTopic),
                                                     kPoolDeviceCfgTopicBase,
                                                     "",
                                                     topicLen)) {
        return MqttBuildResult::PermanentError;
    }
    mqttSvc_->formatTopic(mqttSvc_->ctx, relativeTopic, buildCtx.topic, buildCtx.topicCapacity);
    if (buildCtx.topic[0] == '\0') return MqttBuildResult::PermanentError;
    topicLen = strnlen(buildCtx.topic, buildCtx.topicCapacity);

    buildCtx.payload[0] = '{';
    buildCtx.payload[1] = '\0';
    size_t pos = 1U;
    bool any = false;
    bool truncatedPayload = false;

    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        char slotId[8] = {0};
        bool includeSlot = false;
        if (lockState_()) {
            const PoolDeviceSlot& s = slots_[i];
            includeSlot = s.used && (!runtimeReady_ || s.runtimePublishable);
            if (includeSlot) {
                snprintf(slotId, sizeof(slotId), "%s", s.id ? s.id : "");
            }
            unlockState_();
        }
        if (!includeSlot) continue;

        char moduleJson[POOL_DRIVER_CONFIG_BYTES + 640] = {0};
        bool truncatedModule = false;
        const bool hasAny = cfgStore_->toJsonModule(PoolDeviceSlots::kSlots[i].configModuleName,
                                                    moduleJson,
                                                    sizeof(moduleJson),
                                                    &truncatedModule);
        if (truncatedModule) {
            truncatedPayload = true;
            break;
        }
        if (!hasAny) continue;

        const char* prefix = any ? "," : "";
        const size_t prefixLen = strlen(prefix);
        const size_t idLen = strlen(slotId);
        const size_t jsonLen = strlen(moduleJson);
        const size_t needed = prefixLen + 1U + idLen + 2U + jsonLen;
        if (pos + needed + 1U > buildCtx.payloadCapacity) {
            truncatedPayload = true;
            break;
        }

        memcpy(buildCtx.payload + pos, prefix, prefixLen);
        pos += prefixLen;
        buildCtx.payload[pos++] = '"';
        memcpy(buildCtx.payload + pos, slotId, idLen);
        pos += idLen;
        buildCtx.payload[pos++] = '"';
        buildCtx.payload[pos++] = ':';
        memcpy(buildCtx.payload + pos, moduleJson, jsonLen);
        pos += jsonLen;
        buildCtx.payload[pos] = '\0';
        any = true;
    }

    if (truncatedPayload || pos + 2U > buildCtx.payloadCapacity) {
        if (!writeErrorJson(buildCtx.payload, buildCtx.payloadCapacity, ErrorCode::CfgTruncated, "cfg/pdm")) {
            snprintf(buildCtx.payload, buildCtx.payloadCapacity, "{\"ok\":false}");
        }
        buildCtx.topicLen = (uint16_t)topicLen;
        buildCtx.payloadLen = (uint16_t)strnlen(buildCtx.payload, buildCtx.payloadCapacity);
        buildCtx.qos = 1;
        buildCtx.retain = true;
        return MqttBuildResult::Ready;
    }

    if (!any) {
        LOGW("cfg base skipped: no data for %s", kPoolDeviceCfgTopicBase);
        return MqttBuildResult::NoLongerNeeded;
    }

    buildCtx.payload[pos++] = '}';
    buildCtx.payload[pos] = '\0';
    buildCtx.topicLen = (uint16_t)topicLen;
    buildCtx.payloadLen = (uint16_t)pos;
    buildCtx.qos = 1;
    buildCtx.retain = true;
    return MqttBuildResult::Ready;
}

bool PoolDeviceModule::configureDriver_(uint8_t slot)
{
    auto& s = slots_[slot];
    if (!parsePoolDriverConfig(s.driverJson, s.driverConfig, s.driverError, sizeof(s.driverError))) return false;
    if (!restoreRequestedSpeed_(slot)) {
        snprintf(s.driverError, sizeof(s.driverError), "Requested speed persistence unavailable");
        return false;
    }
    if (s.def.tankCapacityMl > 0 && !poolBinaryControl(s.driverConfig.capabilities.kind) &&
        (!isfinite(poolCalibratedFlow(s.driverConfig, s.driverConfig.capabilities.minimum)) ||
         !isfinite(poolCalibratedFlow(s.driverConfig, s.driverConfig.capabilities.maximum)))) {
        snprintf(s.driverError, sizeof(s.driverError), "Dosing requires a flow curve covering the operating range");
        return false;
    }
    if (!s.def.enabled) return false;
    const auto kind = s.driverConfig.capabilities.kind;
    s.ioId = kind == PoolControlKind::Relay ? s.driverConfig.outputs[0] : IO_ID_INVALID;
    const uint8_t owner = slot + 1;
    if (s.driverConfig.mirror) {
        const IoId id = IO_ID_DO_BASE + slot;
        if (!ioSvc_->claimOutputs || !ioSvc_->writeDigital ||
            ioSvc_->claimOutputs(ioSvc_->ctx, &id, 1, owner) != IO_OK ||
            ioSvc_->writeDigital(ioSvc_->ctx, id, false, millis(), owner) != IO_OK) {
            snprintf(s.driverError, sizeof(s.driverError), "Mirror output unavailable");
            return false;
        }
    }
    if (kind == PoolControlKind::Mqtt && !s.mqttRegistered) {
        snprintf(s.driverError, sizeof(s.driverError), "MQTT unavailable or conflicting topics");
        return false;
    }
    if (!poolRemoteControl(kind)) {
        const uint8_t count = kind == PoolControlKind::Discrete ? s.driverConfig.capabilities.stepCount : 1;
        for (uint8_t i = 0; i < count; ++i) {
            if (s.driverConfig.mirror && s.driverConfig.outputs[i] == IO_ID_DO_BASE + slot) {
                snprintf(s.driverError, sizeof(s.driverError), "Mirror conflicts with speed output");
                return false;
            }
            IoEndpointMeta meta{};
            if (!ioSvc_->meta || ioSvc_->meta(ioSvc_->ctx, s.driverConfig.outputs[i], &meta) != IO_OK ||
                meta.kind != (kind == PoolControlKind::Analog ? IO_KIND_ANALOG_OUT : IO_KIND_DIGITAL_OUT)) {
                snprintf(s.driverError, sizeof(s.driverError), "Output %u unavailable or wrong kind", s.driverConfig.outputs[i]);
                return false;
            }
            if (kind == PoolControlKind::Analog) {
                const float values[] = {s.driverConfig.analogOff,
                    s.driverConfig.capabilities.minimum * s.driverConfig.analogGain + s.driverConfig.analogOffset,
                    s.driverConfig.capabilities.maximum * s.driverConfig.analogGain + s.driverConfig.analogOffset};
                for (float value : values) if (value < meta.minValid || value > meta.maxValid) {
                    snprintf(s.driverError, sizeof(s.driverError), "Analog conversion exceeds endpoint range"); return false;
                }
            }
        }
        if (s.def.enabled && (!ioSvc_->claimOutputs ||
            ioSvc_->claimOutputs(ioSvc_->ctx, s.driverConfig.outputs, count, owner) != IO_OK)) {
            snprintf(s.driverError, sizeof(s.driverError), "Output reservation conflict or pulse output"); return false;
        }
    } else if (kind == PoolControlKind::Rs485) {
        for (uint8_t i = 0; i < slot; ++i) {
            const auto& other = slots_[i];
            if (other.used && other.driverReady && other.def.enabled && s.def.enabled &&
                other.driverConfig.capabilities.kind == PoolControlKind::Rs485 &&
                other.driverConfig.serial.line.busId == s.driverConfig.serial.line.busId &&
                other.driverConfig.serial.address == s.driverConfig.serial.address) {
                snprintf(s.driverError, sizeof(s.driverError), "Duplicate address on serial bus"); return false;
            }
        }
    }
    auto& driver = s.driver.configure(kind);
    if (auto* mqtt = s.driver.mqtt()) mqtt->attach(mqttSvc_);
    if (!driver.begin(s.driverConfig, ioSvc_, serialSvc_, owner)) {
        snprintf(s.driverError, sizeof(s.driverError), "Driver service unavailable"); return false;
    }
    return true;
}
