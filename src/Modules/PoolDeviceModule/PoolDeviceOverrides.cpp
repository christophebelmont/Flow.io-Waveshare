#include "PoolDeviceModule.h"
#include "Core/ErrorCodes.h"
#include "Core/SpiRamJsonDocument.h"
#include "Core/NvsKeys.h"
#include <esp_timer.h>

namespace {
constexpr const char* DurationKey = NvsKeys::PoolDevice::OverrideDuration;
constexpr uint64_t OverrideCountdownPublishMs = 10000;
uint64_t monotonicMs() { return uint64_t(esp_timer_get_time()) / 1000; }
}

bool PoolDeviceModule::overrideSupported_(uint8_t slot) const
{
    if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) return false;
    const auto& config = slots_[slot].driverConfig;
    const auto kind = config.capabilities.kind;
    if (kind == PoolControlKind::Mqtt) return slots_[slot].mqttRegistered;
    const bool serial = kind == PoolControlKind::Rs485;
    const uint8_t count = kind == PoolControlKind::Discrete ? config.capabilities.stepCount : 1;
    if (!serial && (!count || count > POOL_MAX_SPEED_STEPS)) return false;
    for (uint8_t output = 0; !serial && output < count; ++output)
        if (config.outputs[output] == IO_ID_INVALID) return false;
    // A lease must have exclusive ownership of every addressed output, or of
    // the Modbus endpoint. It never writes directly to the hardware.
    for (uint8_t other = 0; other < POOL_DEVICE_MAX; ++other) {
        if (other == slot || !slots_[other].used) continue;
        const auto& binding = slots_[other].driverConfig;
        if (serial) {
            if (binding.capabilities.kind == PoolControlKind::Rs485 &&
                binding.serial.line.busId == config.serial.line.busId &&
                binding.serial.address == config.serial.address) return false;
            continue;
        }
        if (poolRemoteControl(binding.capabilities.kind)) continue;
        for (uint8_t output = 0; output < count; ++output)
            for (uint8_t j = 0; j < POOL_MAX_SPEED_STEPS; ++j)
                if (binding.outputs[j] == config.outputs[output]) return false;
    }
    return true;
}

bool PoolDeviceModule::overrideDependenciesSatisfied_(uint8_t slot, PoolRefusalDetail* why) const
{
    if (!dependenciesSatisfied_(slot, false, why)) return false;
    const auto required = slots_[slot].overridePolicy.requiredOnMask;
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        if (!(required & (uint32_t(1) << i))) continue;
        const auto& parent = slots_[i];
        PoolRefusal reason = PoolRefusal::None;
        if (!parent.used || !parent.def.enabled) reason = PoolRefusal::DependencyDisabled;
        else if (!parent.driverReady || maxUptimeReached_(parent)) reason = PoolRefusal::DependencyBlocked;
        else if (!parent.actualOn) reason = PoolRefusal::DependencyOff;
        else if (parent.feedback.error) reason = PoolRefusal::DependencyFault;
        else if (parent.feedback.quality == PoolFeedbackQuality::Stale) reason = PoolRefusal::DependencyUnconfirmed;
        else continue;
        setDependencyRefusal_(why, reason, i);
        return false;
    }
    return true;
}

bool PoolDeviceModule::overrideReady_(uint8_t slot, PoolRefusalDetail& why) const
{
    const auto& s = slots_[slot];
    if (!overrideSupported_(slot) || !overrideBinding_(slot)) why.reason = PoolRefusal::Unsupported;
    else if (!s.def.enabled) why.reason = PoolRefusal::Disabled;
    else if (!runtimeReady_ || !writesEnabled_) why.reason = PoolRefusal::Starting;
    else if (!s.overridePolicy.ready) why.reason = PoolRefusal::ControlNotReady;
    else if (!s.driverReady) why.reason = PoolRefusal::DriverNotReady;
    else if (s.overrideTimer.pendingSave()) why.reason = PoolRefusal::SavePending;
    else if (!overrideUtc_()) why.reason = PoolRefusal::ClockUnset;
    else return true;
    return false;
}

bool PoolDeviceModule::overrideAllowed_(uint8_t slot, bool on, PoolRefusalDetail& why) const
{
    const auto& s = slots_[slot];
    const auto refuse = [&why](PoolRefusal reason) { why.reason = reason; return false; };
    if (on ? !s.overridePolicy.allowOn : !s.overridePolicy.allowOff) return refuse(PoolRefusal::Controller);
    if (!on) return true;
    if (!overrideDependenciesSatisfied_(slot, &why)) return false;
    if (maxUptimeReached_(s)) return refuse(PoolRefusal::DailyLimit);
    const bool serial = s.driverConfig.capabilities.kind == PoolControlKind::Rs485;
    const bool stale = s.feedback.quality == PoolFeedbackQuality::Stale;
    if (s.feedback.error || stale || (serial && (s.feedback.communicationLost || !s.feedback.observedValid))) {
        if (s.feedback.communicationLost || s.feedback.communicationDegraded) return refuse(PoolRefusal::CommunicationLost);
        return refuse(s.feedback.error ? PoolRefusal::DeviceFault : PoolRefusal::FeedbackStale);
    }
    if (!serial) return true;
    if (s.driverConfig.serial.model == PoolSerialModel::Polytropic && poolFlowProtectionActive(s.feedback.telemetry))
        return refuse(PoolRefusal::HeaterFlowFault);
    return true;
}

PoolDeviceSvcStatus PoolDeviceModule::svcOverrideRefusalImpl_(uint8_t slot, uint8_t on, PoolRefusalDetail* out) const
{
    if (!out) return POOLDEV_SVC_ERR_INVALID_ARG;
    *out = PoolRefusalDetail{};
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) { unlockState_(); return POOLDEV_SVC_ERR_UNKNOWN_SLOT; }
    if (overrideReady_(slot, *out)) (void)overrideAllowed_(slot, on != 0, *out);
    unlockState_();
    if (out->reason == PoolRefusal::Controller) explainPolicyRefusal_(slot, on != 0, *out);
    followRefusalCause_(*out);
    return POOLDEV_SVC_OK;
}

uint32_t PoolDeviceModule::overrideBinding_(uint8_t slot) const
{
    const auto& config = slots_[slot].driverConfig;
    const auto& caps = config.capabilities;
    // Preserve the deployed relay lease format. Non-relay bindings include
    // every output/port or the serial command mapping and use a distinct tag.
    if (caps.kind == PoolControlKind::Relay) {
        IoEndpointMeta output{};
        if (ioSvc_ && ioSvc_->meta) ioSvc_->meta(ioSvc_->ctx, config.outputs[0], &output);
        return uint32_t(config.outputs[0]) | (uint32_t(output.bindingPort) << 16);
    }
    uint32_t hash = 2166136261U;
    auto mix = [&](uint32_t word) {
        for (unsigned byte = 0; byte < 4; ++byte) {
            hash = (hash ^ (word & 0xFFU)) * 16777619U;
            word >>= 8;
        }
    };
    auto mixFloat = [&](float value) { uint32_t bits = 0; memcpy(&bits, &value, sizeof(bits)); mix(bits); };
    mix(uint8_t(caps.kind)); mix(uint8_t(caps.unit));
    mixFloat(caps.minimum); mixFloat(caps.maximum); mixFloat(caps.startup);
    if (caps.kind == PoolControlKind::Mqtt) {
        for (const auto* text : {config.mqtt.commandTopic, config.mqtt.stateTopic, config.mqtt.on,
                                 config.mqtt.off, config.mqtt.stateKey, config.mqtt.stateOn, config.mqtt.stateOff}) {
            for (; *text; ++text) mix(uint8_t(*text));
            mix(0);
        }
    } else if (caps.kind == PoolControlKind::Rs485) {
        const auto& serial = config.serial;
        mix(serial.line.busId); mix(serial.line.baud); mix(serial.line.parity); mix(serial.line.stopBits);
        mix(uint8_t(serial.model)); mix(uint8_t(serial.protocol)); mix(serial.address);
        auto reg = [&](const PoolRegisterOperation& r) {
            mix(r.address); mix(r.function); mix(uint8_t(r.operation)); mix(uint8_t(r.responseLayout));
        };
        reg(serial.run); reg(serial.setpoint); reg(serial.status); reg(serial.feedback);
        mix(uint8_t(serial.control)); mix(serial.hasFeedback); mix(uint8_t(serial.runningSource));
        mix(uint8_t(serial.feedbackType)); mix(serial.runValue); mix(serial.stopValue); mix(serial.runningMask);
        mixFloat(serial.runningThreshold); mixFloat(serial.rawPerUnit); mixFloat(serial.rawOffset);
        mix(serial.rawStep); mix(uint8_t(serial.rawRounding));
        mixFloat(serial.feedbackUnitsPerRaw); mixFloat(serial.feedbackOffset);
        mix(serial.modes.count);
        for (uint8_t i = 0; i < serial.modes.count && i < POOL_MAX_RUN_MODES; ++i) mix(serial.modes.options[i].value);
    } else {
        const uint8_t count = caps.kind == PoolControlKind::Discrete ? caps.stepCount : 1;
        if (!count || count > POOL_MAX_SPEED_STEPS) return 0;
        mix(count);
        for (uint8_t i = 0; i < count; ++i) {
            IoEndpointMeta output{};
            if (!ioSvc_ || !ioSvc_->meta || ioSvc_->meta(ioSvc_->ctx, config.outputs[i], &output) != IO_OK) return 0;
            mix(config.outputs[i]); mix(output.bindingPort);
            if (caps.kind == PoolControlKind::Discrete) mixFloat(caps.steps[i]);
        }
        if (caps.kind == PoolControlKind::Analog) {
            mixFloat(config.analogOff); mixFloat(config.analogGain); mixFloat(config.analogOffset);
        }
    }
    return hash | 0x80000000U;
}

uint64_t PoolDeviceModule::overrideUtc_() const
{
    TimeState state{};
    if (!timeSvc_ || !timeSvc_->currentState || !timeSvc_->currentState(timeSvc_->ctx, &state) ||
        !state.valid || (state.quality != TimeQuality::RtcTrusted && state.quality != TimeQuality::NtpSynced)) return 0;
    return state.currentTimeUtc;
}

bool PoolDeviceModule::saveOverride_(void* ctx, const uint8_t* bytes, size_t len)
{
    auto& slot = *static_cast<PoolDeviceSlot*>(ctx);
    if (len != TimedActuatorOverride::RecordSize || !slot.owner->cfgStore_) return false;
    // Versioned timer record followed by the manual baseline. No countdown writes.
    uint8_t record[TimedActuatorOverride::RecordSize + 1];
    memcpy(record, bytes, len);
    record[len] = slot.overrideBaseline ? 1 : 0;
    return slot.owner->cfgStore_->writeRuntimeBlob(slot.overrideKey, record, sizeof(record));
}

bool PoolDeviceModule::saveOverrideDuration_(void* ctx, const uint8_t* bytes, size_t len)
{
    auto& self = *static_cast<PoolDeviceModule*>(ctx);
    return self.cfgStore_ && self.cfgStore_->writeRuntimeBlob(DurationKey, bytes, len);
}

void PoolDeviceModule::restoreOverrides_()
{
    if (!lockState_()) return;
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        auto& s = slots_[i];
        if (!s.used) continue;
        s.owner = this;
        snprintf(s.overrideKey, sizeof(s.overrideKey), "pdm_ovr_%u", unsigned(i));
        s.overrideTimer.configure(&s, &PoolDeviceModule::saveOverride_);
        uint8_t record[TimedActuatorOverride::RecordSize + 1]{};
        size_t len = 0;
        if (cfgStore_ && cfgStore_->readRuntimeBlob(s.overrideKey, record, sizeof(record), &len)) {
            if (len == sizeof(record) && record[TimedActuatorOverride::RecordSize] <= 1 &&
                s.overrideTimer.restore(record, TimedActuatorOverride::RecordSize)) {
                s.overrideBaseline = record[TimedActuatorOverride::RecordSize] != 0;
                s.overrideRestored = s.overrideTimer.active();
            }
            // A present tombstone always wins over legacy records, including after expiry.
            continue;
        }
        // Migrate the original two leases using their stored slot, not translated roles
        // or current PoolLogic assignment. The destination is durable before adoption.
        for (const auto key : {"ovr_filtr", "ovr_robot"}) {
            if (!cfgStore_ || !cfgStore_->readRuntimeBlob(key, record, sizeof(record), &len) ||
                len != TimedActuatorOverride::RecordSize || record[3] != i) continue;
            TimedActuatorOverride legacy;
            if (!legacy.restore(record, len)) continue;
            if (saveOverride_(&s, record, len)) {
                s.overrideTimer.restore(record, len);
                s.overrideRestored = s.overrideTimer.active();
            } else {
                // A failed migration must not enable a lease, or allow a later
                // reboot to resurrect it after an intervening manual command.
                s.overrideTimer.restore(record, len);
                s.overrideTimer.cancel(ActuatorOverrideReason::Configuration);
            }
            break;
        }
    }
    uint8_t duration[ActuatorOverrideDuration::RecordSize]{};
    size_t len = 0;
    if (cfgStore_ && cfgStore_->readRuntimeBlob(DurationKey, duration, sizeof(duration), &len))
        overrideDuration_.restore(duration, len);
    unlockState_();
}

PoolDeviceSvcStatus PoolDeviceModule::svcSetOverridePoliciesImpl_(const ActuatorOverridePolicy* policies, uint8_t count)
{
    if (!policies || count != POOL_DEVICE_MAX) return POOLDEV_SVC_ERR_INVALID_ARG;
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    for (uint8_t i = 0; i < count; ++i) slots_[i].overridePolicy = policies[i];
    unlockState_();
    return POOLDEV_SVC_OK;
}

PoolDeviceSvcStatus PoolDeviceModule::svcReleaseOverrideImpl_(uint8_t slot, ActuatorOverrideReason reason)
{
    if (!lockState_()) return POOLDEV_SVC_ERR_NOT_READY;
    if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) { unlockState_(); return POOLDEV_SVC_ERR_UNKNOWN_SLOT; }
    const bool saved = slots_[slot].overrideTimer.cancel(reason);
    if (runtimeReady_) tickDevices_(millis(), false);
    unlockState_();
    return saved ? POOLDEV_SVC_OK : POOLDEV_SVC_ERR_IO;
}

uint16_t PoolDeviceModule::svcOverrideDurationImpl_() const
{
    if (!lockState_()) return ActuatorOverrideDuration::DefaultMinutes;
    const auto minutes = overrideDuration_.minutes();
    unlockState_();
    return minutes;
}

bool PoolDeviceModule::resolveOverride_(uint8_t slot, bool safe, uint64_t now, bool& refreshCountdown)
{
    auto& s = slots_[slot];
    auto& timer = s.overrideTimer;
    const auto previous = s.control;
    const bool supported = overrideSupported_(slot);
    if (timer.active()) {
        const uint32_t binding = supported ? overrideBinding_(slot) : 0U;
        if (!binding || timer.slot() != slot || timer.binding() != binding)
            timer.cancel(ActuatorOverrideReason::Configuration);
    }
    timer.tick(overrideUtc_(), now);
    const auto state = timer.state(now);
    const bool dependenciesReady = overrideDependenciesSatisfied_(slot);
    // A restored request waits for its dependencies to finish their own boot
    // recovery. Once applied, any dependency loss cancels it instead of rearming.
    const bool restoringDependencies = s.overrideRestored && !dependenciesReady &&
        !maxUptimeReached_(s) && !s.feedback.error && s.feedback.quality != PoolFeedbackQuality::Stale;
    const bool safetyCancelled = writesEnabled_ && s.overridePolicy.ready && timer.active() &&
        (!s.def.enabled || !s.driverReady || (state.value ? (!s.overridePolicy.allowOn || ((!safe || !dependenciesReady) && !restoringDependencies)) : !s.overridePolicy.allowOff));
    if (safetyCancelled) {
        timer.cancel(ActuatorOverrideReason::Safety);
        if (state.value) s.desiredOn = s.desired.running = false;
    }
    if (now >= s.overrideRetryMs) { timer.flush(); s.overrideRetryMs = now + 5000; }
    s.control = timer.state(now);
    s.control.supported = supported;
    s.control.automatic = s.overridePolicy.automatic;
    s.control.available = supported && runtimeReady_ && writesEnabled_ && s.overridePolicy.ready &&
        s.def.enabled && s.driverReady && overrideUtc_() && !timer.pendingSave();
    const bool controlChanged = !sameActuatorControl(previous, s.control);
    refreshCountdown = !controlChanged && s.control.mode == ActuatorControlMode::Forced &&
        now - s.overridePublishMs >= OverrideCountdownPublishMs;
    if (controlChanged || refreshCountdown) {
        s.overridePublishMs = now;
        if (dataStore_) dataStore_->notifyChanged(DataKeys::PoolDeviceOverrideBase + slot);
    }
    // IO-level presentation belongs to a single relay output only. A multi-
    // speed or serial lease is represented exclusively by its pool-device slot.
    if (ioSvc_ && ioSvc_->setOutputControlState && supported &&
        s.driverConfig.capabilities.kind == PoolControlKind::Relay)
        ioSvc_->setOutputControlState(ioSvc_->ctx, s.driverConfig.outputs[0], slot + 1, &s.control, refreshCountdown);
    if (s.control.mode == ActuatorControlMode::WaitingTime || s.control.mode == ActuatorControlMode::PersistenceError)
        return false;
    if (s.control.mode == ActuatorControlMode::Forced) {
        // A restored serial ON lease waits for the first valid observation.
        // A stop is never delayed for missing readback. The deadline continues
        // to elapse during initialization and no new lease is manufactured.
        const bool waitingSerialObservation = s.overrideRestored && s.control.value &&
            s.driverConfig.capabilities.kind == PoolControlKind::Rs485 && !s.feedback.observedValid;
        const bool apply = s.overridePolicy.ready && (!s.control.value || dependenciesReady) && !waitingSerialObservation;
        if (apply && writesEnabled_) s.overrideRestored = false;
        return apply && s.control.value;
    }
    return safetyCancelled && state.value ? false : s.desiredOn;
}

bool PoolDeviceModule::cmdOverride_(void* ctx, const CommandRequest& req, char* out, size_t len)
{ return static_cast<PoolDeviceModule*>(ctx)->svcOverrideCommandImpl_(req, out, len, ActuatorOverrideCommand::FromArgs); }
bool PoolDeviceModule::cmdOverrideOn_(void* ctx, const CommandRequest& req, char* out, size_t len)
{ return static_cast<PoolDeviceModule*>(ctx)->svcOverrideCommandImpl_(req, out, len, ActuatorOverrideCommand::On); }
bool PoolDeviceModule::cmdOverrideOff_(void* ctx, const CommandRequest& req, char* out, size_t len)
{ return static_cast<PoolDeviceModule*>(ctx)->svcOverrideCommandImpl_(req, out, len, ActuatorOverrideCommand::Off); }
bool PoolDeviceModule::cmdOverrideRelease_(void* ctx, const CommandRequest& req, char* out, size_t len)
{ return static_cast<PoolDeviceModule*>(ctx)->svcOverrideCommandImpl_(req, out, len, ActuatorOverrideCommand::Release); }
bool PoolDeviceModule::cmdOverrideDuration_(void* ctx, const CommandRequest& req, char* out, size_t len)
{ return static_cast<PoolDeviceModule*>(ctx)->svcOverrideCommandImpl_(req, out, len, ActuatorOverrideCommand::Duration); }
bool PoolDeviceModule::cmdOverrideSelect_(void* ctx, const CommandRequest& req, char* out, size_t len)
{ return static_cast<PoolDeviceModule*>(ctx)->svcOverrideCommandImpl_(req, out, len, ActuatorOverrideCommand::Select); }

bool PoolDeviceModule::svcOverrideCommandImpl_(const CommandRequest& req, char* reply, size_t replyLen, ActuatorOverrideCommand action)
{
    constexpr const char* where = "pooldevice.override";
    PoolRefusalDetail why;
    if (!lockState_()) {
        why.reason = PoolRefusal::Busy;
        writeRefusal_(reply, replyLen, ErrorCode::NotReady, where, why);
        return false;
    }
    auto fail = [&](ErrorCode code) { unlockState_(); writeRefusal_(reply, replyLen, code, where, why); return false; };
    SpiRamJsonDocument doc(768);
    const char* json = req.args ? req.args : req.json;
    if (json && deserializeJson(doc, json)) return fail(ErrorCode::BadCmdJson);
    JsonObjectConst args = doc["args"].is<JsonObjectConst>() ? doc["args"].as<JsonObjectConst>() : doc.as<JsonObjectConst>();
    DataKey panelChange = 0;
    if (action == ActuatorOverrideCommand::Duration) {
        if (!args["minutes"].is<uint16_t>() || !args["minutes"].as<uint16_t>() ||
            args["minutes"].as<uint16_t>() > ActuatorOverrideDuration::MaxMinutes) return fail(ErrorCode::BadCmdJson);
        const uint16_t minutes = args["minutes"].as<uint16_t>();
        if (minutes != overrideDuration_.minutes()) panelChange = DataKeys::PoolDeviceOverrideDuration;
        if (!overrideDuration_.set(minutes, this, saveOverrideDuration_)) return fail(ErrorCode::Failed);
    } else {
        uint8_t slot = overrideSelection_;
        const bool explicitSlot = args.containsKey("slot");
        if (explicitSlot) {
            if (!args["slot"].is<uint8_t>()) return fail(ErrorCode::BadSlot);
            slot = args["slot"].as<uint8_t>();
        }
        if (action == ActuatorOverrideCommand::Select) {
            if (explicitSlot || !args["option"].is<const char*>()) return fail(ErrorCode::BadCmdJson);
            slot = 0xFF;
            // Exact membership in the advertised option catalogue; labels are never parsed.
            for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i)
                if (overrideSupported_(i) && strcmp(args["option"], slots_[i].overrideOption) == 0) { slot = i; break; }
        }
        if (slot >= POOL_DEVICE_MAX || !slots_[slot].used) return fail(ErrorCode::BadSlot);
        auto& s = slots_[slot];
        if (action == ActuatorOverrideCommand::Select) {
            if (overrideSelection_ != slot) panelChange = DataKeys::PoolDeviceOverrides;
            overrideSelection_ = slot;
        } else if (action == ActuatorOverrideCommand::Release) {
            if (!s.overrideTimer.cancel(ActuatorOverrideReason::Released)) {
                tickDevices_(millis(), false);
                why.reason = PoolRefusal::SaveFailed;
                return fail(ErrorCode::Failed);
            }
        } else {
            if (!overrideReady_(slot, why))
                return fail(why.reason == PoolRefusal::Disabled ? ErrorCode::Disabled : ErrorCode::NotReady);
            const uint32_t binding = overrideBinding_(slot);
            bool value = action == ActuatorOverrideCommand::On;
            if (action == ActuatorOverrideCommand::FromArgs) {
                if (!explicitSlot || !args["value"].is<bool>()) return fail(ErrorCode::BadCmdJson);
                value = args["value"].as<bool>();
            }
            uint32_t duration = overrideDuration_.seconds();
            if (args.containsKey("duration_s")) {
                if (!args["duration_s"].is<uint32_t>()) return fail(ErrorCode::BadCmdJson);
                duration = args["duration_s"].as<uint32_t>();
            } else if (explicitSlot) return fail(ErrorCode::BadCmdJson);
            if (!duration || duration > TimedActuatorOverride::MaxDurationSec) return fail(ErrorCode::BadCmdJson);
            // The configured speed/mode remains the guided setpoint; forcing
            // changes running only. Serial starts need a valid observation,
            // including acknowledged estimated state for write-only drivers.
            auto target = s.desired;
            target.running = value;
            if (!validatePoolTarget(s.driverConfig, target)) return fail(ErrorCode::BadCmdJson);
            if (!overrideAllowed_(slot, value, why)) {
                unlockState_();
                if (why.reason == PoolRefusal::Controller) explainPolicyRefusal_(slot, value, why);
                followRefusalCause_(why);
                writeRefusal_(reply, replyLen, ErrorCode::InterlockBlocked, where, why);
                return false;
            }
            s.interlockState = PoolInterlockState::Ready;
            const bool previousBaseline = s.overrideBaseline;
            s.overrideBaseline = s.desiredOn;
            if (!s.overrideTimer.start(slot, binding, value, duration, overrideUtc_(), monotonicMs())) {
                s.overrideBaseline = previousBaseline;
                why.reason = PoolRefusal::SaveFailed;
                return fail(ErrorCode::Failed);
            }
            s.overrideRestored = false;
            char title[ACTIVITY_TITLE_MAX]{};
            char detail[ACTIVITY_DETAIL_MAX]{};
            snprintf(title, sizeof(title), "%s : forçage %s demandé", s.def.label, value ? "ON" : "OFF");
            snprintf(detail, sizeof(detail), "Forçage %s de %s (%s) pendant %lu s, enregistré. Retour guidé à l'échéance.",
                value ? "ON" : "OFF", s.def.label, s.id, (unsigned long)duration);
            emitActivity_(value ? ActivityCode::PoolLogicOverrideOnRequested : ActivityCode::PoolLogicOverrideOffRequested,
                ActivitySource::Manual, ActivitySeverity::Info, ActivityRole::None,
                value ? ActivityState::RequestedOn : ActivityState::RequestedOff, ActivityReason::Manual,
                slot, title, detail, "back_hand", req.actor);
        }
    }
    if (runtimeReady_) tickDevices_(millis(), false);
    if (dataStore_ && panelChange) dataStore_->notifyChanged(panelChange);
    snprintf(reply, replyLen, "{\"ok\":true,\"duration_minutes\":%u,\"persisted\":%s}",
        unsigned(overrideDuration_.minutes()), action == ActuatorOverrideCommand::Select ? "false" : "true");
    unlockState_();
    return true;
}

bool PoolDeviceModule::buildOverrideSnapshot_(bool all, char* out, size_t len, uint32_t& maxTsOut) const
{
    if (!lockState_()) return false;
    SpiRamJsonDocument doc(all ? POOL_DEVICE_MAX * 768U : 1536);
    const auto now = monotonicMs();
    auto writeDevice = [&](JsonObject object, uint8_t slot) {
        const auto& s = slots_[slot];
        writeActuatorControlJson(object, s.overrideTimer.presentation(now, s.control));
        object["slot"] = slot;
        object["name"] = s.def.label;
        object["actual_on"] = s.actualOn;
        object["guided_on"] = s.desiredOn;
    };
    if (all) {
        auto actuators = doc.createNestedObject("actuators");
        unsigned count = 0;
        for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
            if (!overrideSupported_(i)) continue;
            writeDevice(actuators.createNestedObject(slots_[i].id), i);
            if (slots_[i].overrideTimer.active()) ++count;
        }
        doc["active_count"] = count;
    } else {
        if (overrideSelection_ < POOL_DEVICE_MAX) {
            writeDevice(doc.to<JsonObject>(), overrideSelection_);
            doc["id"] = slots_[overrideSelection_].id;
            doc["selection"] = slots_[overrideSelection_].overrideOption;
        } else {
            writeActuatorControlJson(doc, ActuatorControlState{});
            doc["selection"] = "";
        }
        doc["duration_minutes"] = overrideDuration_.minutes();
    }
    const bool ok = !doc.overflowed() && measureJson(doc) < len;
    if (ok) serializeJson(doc, out, len);
    maxTsOut = millis() ? millis() : 1;
    unlockState_();
    return ok;
}
