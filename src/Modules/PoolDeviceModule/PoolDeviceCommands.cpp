/**
 * @file PoolDeviceCommands.cpp
 * @brief Command handlers for manual pool device actions.
 */

#include "PoolDeviceModule.h"
#include "Core/Values/VolumeUnits.h"
#include "Core/ErrorCodes.h"
#include "Domain/Pool/PoolIds.h"
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::PoolDeviceModule)
#include "Core/ModuleLog.h"
#include "Core/SpiRamJsonDocument.h"
#include <stdlib.h>
#include <string.h>

namespace {
// Commands accept either a plain args object or a wrapped root payload.
bool parseCmdArgsObject_(const CommandRequest& req, JsonDocument& doc, JsonObjectConst& outObj)
{
    if (doc.capacity() == 0U) return false;

    doc.clear();
    const char* json = req.args ? req.args : req.json;
    if (!json || json[0] == '\0') return false;

    const DeserializationError err = deserializeJson(doc, json);
    if (!err && doc.is<JsonObject>()) {
        outObj = doc.as<JsonObjectConst>();
        return true;
    }

    if (req.json && req.json[0] != '\0' && req.args != req.json) {
        doc.clear();
        const DeserializationError rootErr = deserializeJson(doc, req.json);
        if (rootErr || !doc.is<JsonObjectConst>()) return false;
        JsonVariantConst argsVar = doc["args"];
        if (argsVar.is<JsonObjectConst>()) {
            outObj = argsVar.as<JsonObjectConst>();
            return true;
        }
    }

    return false;
}

void writeCmdError_(char* reply, size_t replyLen, const char* where, ErrorCode code)
{
    if (!writeErrorJson(reply, replyLen, code, where)) {
        snprintf(reply, replyLen, "{\"ok\":false}");
    }
}

void writeCmdErrorSlot_(char* reply, size_t replyLen, const char* where, ErrorCode code, uint8_t slot)
{
    if (!writeErrorJsonWithSlot(reply, replyLen, code, where, slot)) {
        snprintf(reply, replyLen, "{\"ok\":false}");
    }
}

} // namespace

bool PoolDeviceModule::cmdPoolWrite_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen)
{
    PoolDeviceModule* self = static_cast<PoolDeviceModule*>(userCtx);
    if (!self) return false;
    return self->handlePoolWrite_(req, reply, replyLen);
}

bool PoolDeviceModule::cmdPoolRefill_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen)
{
    PoolDeviceModule* self = static_cast<PoolDeviceModule*>(userCtx);
    if (!self) return false;
    return self->handlePoolRefill_(req, reply, replyLen);
}

bool PoolDeviceModule::cmdPoolResetUptime_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen)
{
    PoolDeviceModule* self = static_cast<PoolDeviceModule*>(userCtx);
    if (!self) return false;
    return self->handlePoolResetUptime_(req, reply, replyLen);
}

bool PoolDeviceModule::cmdPoolResetUptimeAll_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen)
{
    PoolDeviceModule* self = static_cast<PoolDeviceModule*>(userCtx);
    if (!self) return false;
    return self->handlePoolResetUptimeAll_(req, reply, replyLen);
}

ActivityRole PoolDeviceModule::activityRoleForSlot_(uint8_t slot) const
{
    if (slot == PoolIds::DeviceFiltrationPump) return ActivityRole::Filtration;
    if (slot == PoolIds::DeviceChlorineGenerator) return ActivityRole::Swg;
    if (slot == PoolIds::DeviceRobot) return ActivityRole::Robot;
    if (slot == PoolIds::DeviceFillPump) return ActivityRole::Filling;
    if (slot == PoolIds::DevicePhPump) return ActivityRole::Ph;
    if (slot == PoolIds::DeviceChlorinePump) return ActivityRole::Disinfection;
    if (slot == PoolIds::DeviceWaterHeater) return ActivityRole::Heater;
    return ActivityRole::None;
}

void PoolDeviceModule::emitActivity_(ActivityCode code,
                                     ActivitySource source,
                                     ActivitySeverity severity,
                                     ActivityRole role,
                                     ActivityState state,
                                     ActivityReason reason,
                                     uint8_t slot,
                                     const char* title,
                                     const char* detail,
                                     const char* icon,
                                     const Actor& actor) const
{
    if (!activityLogSvc_ || !activityLogSvc_->emit) return;
    ActivityEvent event{};
    event.actor = actor;
    event.code = (uint16_t)code;
    event.domain = (uint8_t)ActivityDomain::PoolDevice;
    event.source = (uint8_t)source;
    event.severity = (uint8_t)severity;
    event.role = (uint8_t)role;
    event.state = (uint8_t)state;
    event.reason = (uint8_t)reason;
    event.targetSlot = slot;
    snprintf(event.title, sizeof(event.title), "%s", title ? title : "Action piscine");
    snprintf(event.detail, sizeof(event.detail), "%s", detail ? detail : "");
    snprintf(event.icon, sizeof(event.icon), "%s", icon ? icon : "touch_app");
    (void)activityLogSvc_->emit(activityLogSvc_->ctx, &event);
}


bool PoolDeviceModule::handlePoolWrite_(const CommandRequest& req, char* reply, size_t replyLen)
{
    SpiRamJsonDocument argsDoc(Limits::JsonCmdPoolDeviceBuf);
    JsonObjectConst args;
    if (!parseCmdArgsObject_(req, argsDoc, args)) {
        writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::MissingArgs);
        return false;
    }

    if (!args.containsKey("slot")) {
        writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::MissingSlot);
        return false;
    }
    if (!args["slot"].is<uint8_t>()) {
        writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::BadSlot);
        return false;
    }
    const uint8_t slot = args["slot"].as<uint8_t>();
    if (slot >= POOL_DEVICE_MAX) {
        writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::BadSlot);
        return false;
    }

    if (!args.containsKey("value")) {
        writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::MissingValue);
        return false;
    }

    JsonVariantConst value = args["value"];
    bool requested = false;
    if (value.is<bool>()) {
        requested = value.as<bool>();
    } else if (value.is<uint8_t>() && value.as<uint8_t>() <= 1) {
        requested = value.as<uint8_t>() == 1;
    } else {
        writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::MissingValue);
        return false;
    }

    PoolRefusalDetail why;
    PoolDeviceSvcStatus st;
    if (args.containsKey("setpoint") || args.containsKey("mode")) {
        if ((args.containsKey("setpoint") && !args["setpoint"].is<float>()) ||
            (args.containsKey("mode") && !args["mode"].is<uint8_t>())) {
            writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::MissingValue); return false;
        }
        if (!lockState_()) { writeCmdError_(reply, replyLen, "pooldevice.write", ErrorCode::NotReady); return false; }
        syncConfigurationSetpoint_(slot);
        auto target = slots_[slot].desired;
        target.running = requested;
        if (args.containsKey("setpoint")) target.setpoint = args["setpoint"].as<float>();
        if (args.containsKey("mode")) target.mode = args["mode"].as<uint8_t>();
        st = setTarget_(slot, &target, true, &why);
        unlockState_();
    } else st = setRunning_(slot, requested ? 1U : 0U, true, nullptr, &why);
    if (st != POOLDEV_SVC_OK) {
        ErrorCode code = ErrorCode::Failed;
        if (st == POOLDEV_SVC_ERR_UNKNOWN_SLOT) code = ErrorCode::UnknownSlot;
        else if (st == POOLDEV_SVC_ERR_NOT_READY) code = ErrorCode::NotReady;
        else if (st == POOLDEV_SVC_ERR_DISABLED) code = ErrorCode::Disabled;
        else if (st == POOLDEV_SVC_ERR_INTERLOCK) code = ErrorCode::InterlockBlocked;
        else if (st == POOLDEV_SVC_ERR_MAX_UPTIME) code = ErrorCode::MaxUptimeReached;
        else if (st == POOLDEV_SVC_ERR_IO) code = ErrorCode::IoError;
        if (why.reason == PoolRefusal::Controller) explainManualRefusal_(slot, requested, why);
        followRefusalCause_(why);
        writeRefusal_(reply, replyLen, code, "pooldevice.write", why, &slot);
        return false;
    }

    char label[sizeof(PoolDeviceDefinition::label)] = {0};
    if (lockState_()) {
        if (slots_[slot].used) {
            snprintf(label,
                     sizeof(label),
                     "%s",
                     slots_[slot].def.label[0] ? slots_[slot].def.label : (slots_[slot].id ? slots_[slot].id : ""));
        }
        unlockState_();
    }
    LOGI("Manual %s %s (slot=%u)",
         requested ? "Start" : "Stop",
         label[0] ? label : "Pool Device",
         (unsigned)slot);
    char title[48] = {0};
    char detail[128] = {0};
    const char* display = label[0] ? label : "Équipement piscine";
    snprintf(title, sizeof(title), "%s %s", display, requested ? "démarré manuellement" : "arrêté manuellement");
    snprintf(detail, sizeof(detail), "Commande manuelle appliquée au slot %u.", (unsigned)slot);
    emitActivity_(requested ? ActivityCode::PoolDeviceManualStart : ActivityCode::PoolDeviceManualStop,
                  ActivitySource::Manual,
                  requested ? ActivitySeverity::Success : ActivitySeverity::Info,
                  activityRoleForSlot_(slot),
                  requested ? ActivityState::RequestedOn : ActivityState::RequestedOff,
                  ActivityReason::Manual,
                   slot,
                   title,
                   detail,
                   requested ? "play_arrow" : "stop",
                   req.actor);
    snprintf(reply, replyLen, "{\"ok\":true,\"slot\":%u}", (unsigned)slot);
    return true;
}

bool PoolDeviceModule::handlePoolRefill_(const CommandRequest& req, char* reply, size_t replyLen)
{
    SpiRamJsonDocument argsDoc(Limits::JsonCmdPoolDeviceBuf);
    JsonObjectConst args;
    if (!parseCmdArgsObject_(req, argsDoc, args)) {
        writeCmdError_(reply, replyLen, "pool.refill", ErrorCode::MissingArgs);
        return false;
    }

    if (!args.containsKey("slot")) {
        writeCmdError_(reply, replyLen, "pool.refill", ErrorCode::MissingSlot);
        return false;
    }
    if (!args["slot"].is<uint8_t>()) {
        writeCmdError_(reply, replyLen, "pool.refill", ErrorCode::BadSlot);
        return false;
    }
    const uint8_t slot = args["slot"].as<uint8_t>();
    if (slot >= POOL_DEVICE_MAX) {
        writeCmdError_(reply, replyLen, "pool.refill", ErrorCode::BadSlot);
        return false;
    }

    float remaining = 0.0f;
    if (!lockState_()) {
        writeCmdErrorSlot_(reply, replyLen, "pool.refill", ErrorCode::NotReady, slot);
        return false;
    }
    if (!slots_[slot].used) {
        unlockState_();
        writeCmdErrorSlot_(reply, replyLen, "pool.refill", ErrorCode::UnknownSlot, slot);
        return false;
    }
    remaining = VolumeUnits::millilitresToLitres(slots_[slot].def.tankCapacityMl);
    unlockState_();

    if (args.containsKey("remaining_l")) {
        JsonVariantConst rem = args["remaining_l"];
        if (rem.is<float>() || rem.is<double>() || rem.is<int32_t>() || rem.is<uint32_t>()) {
            remaining = rem.as<float>();
        } else if (rem.is<const char*>()) {
            const char* s = rem.as<const char*>();
            remaining = s ? (float)atof(s) : remaining;
        }
    }

    const PoolDeviceSvcStatus st = svcRefillTankImpl_(slot, remaining);
    if (st != POOLDEV_SVC_OK) {
        const ErrorCode code = (st == POOLDEV_SVC_ERR_UNKNOWN_SLOT) ? ErrorCode::UnknownSlot : ErrorCode::Failed;
        writeCmdErrorSlot_(reply, replyLen, "pool.refill", code, slot);
        return false;
    }

    float applied = 0.0f;
    char label[sizeof(PoolDeviceDefinition::label)] = {0};
    if (lockState_()) {
        if (slots_[slot].used) {
            applied = slots_[slot].tankRemainingL;
            snprintf(label,
                     sizeof(label),
                     "%s",
                     slots_[slot].def.label[0] ? slots_[slot].def.label : (slots_[slot].id ? slots_[slot].id : ""));
        }
        unlockState_();
    }
    char title[48] = {0};
    char detail[128] = {0};
    snprintf(title,
             sizeof(title),
             "%s rempli",
             label[0] ? label : "Réservoir");
    snprintf(detail,
             sizeof(detail),
             "Niveau réservoir mis à %.3f L pour le slot %u.",
             (double)applied,
             (unsigned)slot);
    emitActivity_(ActivityCode::PoolDeviceTankRefill,
                  ActivitySource::Manual,
                  ActivitySeverity::Success,
                  activityRoleForSlot_(slot),
                  ActivityState::None,
                  ActivityReason::Manual,
                   slot,
                   title,
                   detail,
                   "water_drop",
                   req.actor);
    snprintf(reply, replyLen, "{\"ok\":true,\"slot\":%u,\"remaining_l\":%.3f}", (unsigned)slot, (double)applied);
    return true;
}

bool PoolDeviceModule::handlePoolResetUptime_(const CommandRequest& req, char* reply, size_t replyLen)
{
    SpiRamJsonDocument argsDoc(Limits::JsonCmdPoolDeviceBuf);
    JsonObjectConst args;
    if (!parseCmdArgsObject_(req, argsDoc, args)) {
        writeCmdError_(reply, replyLen, "pool.uptime.reset", ErrorCode::MissingArgs);
        return false;
    }

    if (!args.containsKey("slot")) {
        writeCmdError_(reply, replyLen, "pool.uptime.reset", ErrorCode::MissingSlot);
        return false;
    }
    if (!args["slot"].is<uint8_t>()) {
        writeCmdError_(reply, replyLen, "pool.uptime.reset", ErrorCode::BadSlot);
        return false;
    }

    const uint8_t slot = args["slot"].as<uint8_t>();
    if (slot >= POOL_DEVICE_MAX) {
        writeCmdError_(reply, replyLen, "pool.uptime.reset", ErrorCode::BadSlot);
        return false;
    }
    if (!resetUptimeSlot_(slot)) {
        writeCmdErrorSlot_(reply, replyLen, "pool.uptime.reset", ErrorCode::UnknownSlot, slot);
        return false;
    }

    char label[sizeof(PoolDeviceDefinition::label)] = {0};
    if (lockState_()) {
        tickDevices_(millis(), false);
        if (slots_[slot].used) {
            snprintf(label,
                     sizeof(label),
                     "%s",
                     slots_[slot].def.label[0] ? slots_[slot].def.label : (slots_[slot].id ? slots_[slot].id : ""));
        }
        unlockState_();
    }
    LOGI("Reset uptime %s (slot=%u)",
         label[0] ? label : "Pool Device",
         (unsigned)slot);
    char title[48] = {0};
    char detail[128] = {0};
    snprintf(title,
             sizeof(title),
             "Compteurs %s remis à zéro",
             label[0] ? label : "équipement");
    snprintf(detail, sizeof(detail), "Compteurs journaliers/hebdomadaires/mensuels remis à zéro pour le slot %u.", (unsigned)slot);
    emitActivity_(ActivityCode::PoolDeviceUptimeReset,
                  ActivitySource::Manual,
                  ActivitySeverity::Info,
                  activityRoleForSlot_(slot),
                  ActivityState::None,
                  ActivityReason::Manual,
                   slot,
                   title,
                   detail,
                   "restart_alt",
                   req.actor);
    snprintf(reply, replyLen, "{\"ok\":true,\"slot\":%u}", (unsigned)slot);
    return true;
}

bool PoolDeviceModule::handlePoolResetUptimeAll_(const CommandRequest& req, char* reply, size_t replyLen)
{
    const uint8_t resetCount = resetUptimeAll_();
    if (lockState_()) {
        tickDevices_(millis(), false);
        unlockState_();
    }
    LOGI("Reset uptime all (count=%u)", (unsigned)resetCount);
    char detail[96] = {0};
    snprintf(detail, sizeof(detail), "%u équipement(s) remis à zéro.", (unsigned)resetCount);
    emitActivity_(ActivityCode::PoolDeviceUptimeReset,
                  ActivitySource::Manual,
                  ActivitySeverity::Info,
                  ActivityRole::None,
                  ActivityState::None,
                  ActivityReason::Manual,
                   ACTIVITY_TARGET_NONE,
                   "Tous les compteurs piscine remis à zéro",
                   detail,
                   "restart_alt",
                   req.actor);
    snprintf(reply, replyLen, "{\"ok\":true,\"reset\":%u}", (unsigned)resetCount);
    return true;
}

bool PoolDeviceModule::resetUptimeSlot_(uint8_t slot)
{
    if (!lockState_()) return false;
    if (slot >= POOL_DEVICE_MAX) {
        unlockState_();
        return false;
    }
    PoolDeviceSlot& s = slots_[slot];
    if (!s.used) {
        unlockState_();
        return false;
    }

    PeriodKeys keys{};
    const bool hasKeys = currentPeriodKeys_(keys);

    s.runningMsDay = 0;
    s.unconfirmedMsDay = 0;
    s.runningMsWeek = 0;
    s.runningMsMonth = 0;
    s.injectedMlDay = 0.0f;
    s.injectedMlWeek = 0.0f;
    s.injectedMlMonth = 0.0f;
    if (hasKeys) {
        s.dayKey = keys.day;
        s.weekKey = keys.week;
        s.monthKey = keys.month;
    }

    // Clear local max-uptime latch immediately; tickDevices_ will re-evaluate
    // interlocks and publish updated runtime state/metrics right away.
    if (s.blockReason == POOL_DEVICE_BLOCK_MAX_UPTIME) {
        s.blockReason = POOL_DEVICE_BLOCK_NONE;
    }
    s.forceMetricsCommit = true;
    s.persistDirty = true;
    s.persistImmediate = true;
    unlockState_();
    return true;
}

uint8_t PoolDeviceModule::resetUptimeAll_()
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        if (resetUptimeSlot_(i)) ++count;
    }
    return count;
}

bool PoolDeviceModule::cmdPoolSetpoint_(void* ctx, const CommandRequest& req, char* reply, size_t length)
{
    auto* self = static_cast<PoolDeviceModule*>(ctx);
    return self && self->handlePoolTarget_(req, reply, length, TargetField::Setpoint);
}

bool PoolDeviceModule::cmdPoolMode_(void* ctx, const CommandRequest& req, char* reply, size_t length)
{
    auto* self = static_cast<PoolDeviceModule*>(ctx);
    return self && self->handlePoolTarget_(req, reply, length, TargetField::Mode);
}

bool PoolDeviceModule::handlePoolTarget_(const CommandRequest& req, char* reply, size_t length, TargetField field)
{
    const char* command = field == TargetField::Mode ? "pooldevice.mode" : "pooldevice.setpoint";
    SpiRamJsonDocument doc(Limits::JsonCmdPoolDeviceBuf);
    JsonObjectConst args;
    if (!parseCmdArgsObject_(req, doc, args) || !args["slot"].is<uint8_t>() ||
        (field == TargetField::Mode ? !args["value"].is<uint8_t>() : !args["value"].is<float>())) {
        writeCmdError_(reply, length, command, ErrorCode::MissingArgs); return false;
    }
    const uint8_t slot = args["slot"].as<uint8_t>();
    if (slot >= POOL_DEVICE_MAX || !lockState_()) {
        writeCmdError_(reply, length, command, ErrorCode::BadSlot); return false;
    }
    syncConfigurationSetpoint_(slot);
    PoolDeviceTarget target = slots_[slot].desired;
    if (field == TargetField::Mode) target.mode = args["value"].as<uint8_t>();
    else target.setpoint = args["value"].as<float>();
    const auto result = svcSetTargetImpl_(slot, &target);
    unlockState_();
    if (result != POOLDEV_SVC_OK) {
        writeCmdError_(reply, length, command, ErrorCode::Failed); return false;
    }
    snprintf(reply, length, "{\"ok\":true,\"accepted\":true,\"slot\":%u}", unsigned(slot));
    return true;
}
