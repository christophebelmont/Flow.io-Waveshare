/**
 * @file PoolDeviceRefusal.cpp
 * @brief Explain refused commands from published services. Never authorizes or blocks an action.
 *
 * The pool controller publishes its decision (allowed or not), not its cause.
 * After a refusal, the cause is looked up in the same public sources: operating
 * mode, active alarms, configured sensors. An unexplained refusal stays
 * PoolRefusal::Controller rather than being guessed.
 */
#include "PoolDeviceModule.h"
#include "Core/ErrorCodes.h"
#include "Core/Services/PoolRefusalJson.h"
#include <time.h>

void PoolDeviceModule::writeRefusal_(char* reply, size_t len, ErrorCode code, const char* where,
                                     const PoolRefusalDetail& why, const uint8_t* slot)
{
    if (why.reason != PoolRefusal::None) {
        StaticJsonDocument<kPoolRefusalJsonCapacity> doc;
        doc["ok"] = false;
        if (slot) doc["slot"] = *slot;
        JsonObject err = doc.createNestedObject("err");
        err["code"] = errorCodeStr(code);
        err["where"] = where;
        err["retryable"] = errorCodeRetryable(code);
        writePoolRefusalFields(err, why);
        if (!doc.overflowed() && measureJson(doc) < len) {
            serializeJson(doc, reply, len);
            return;
        }
    }
    // Callers with a small buffer still receive the original error envelope.
    const bool written = slot ? writeErrorJsonWithSlot(reply, len, code, where, *slot)
                              : writeErrorJson(reply, len, code, where);
    if (!written) snprintf(reply, len, "{\"ok\":false}");
}

bool PoolDeviceModule::readPoolConfig_(const char* module, const char* key, double& out) const
{
    if (!cfgSvc_ || !cfgSvc_->visitValues) return false;
    struct Capture { double value = 0; bool found = false; } capture;
    (void)cfgSvc_->visitValues(cfgSvc_->ctx, module, key, [](void* ctx, const char*, const ConfigReadValue& v) {
        auto* c = static_cast<Capture*>(ctx);
        c->found = v.type == ConfigReadValue::Type::Integer || v.type == ConfigReadValue::Type::Real;
        c->value = v.type == ConfigReadValue::Type::Real ? v.real : double(v.integer);
    }, &capture);
    out = capture.value;
    return capture.found;
}

bool PoolDeviceModule::readPoolAnalog_(const char* idKey, float& out) const
{
    double id = 0;
    if (!ioSvc_ || !readPoolConfig_("poollogic/sensors", idKey, id)) return false;
    // Same physical sample as the controller, even when its publication is suppressed.
    const auto read = ioSvc_->readAnalogRaw ? ioSvc_->readAnalogRaw : ioSvc_->readAnalog;
    return read && read(ioSvc_->ctx, IoId(id), &out, nullptr, nullptr) == IO_OK;
}

void PoolDeviceModule::explainManualRefusal_(uint8_t slot, bool on, PoolRefusalDetail& why) const
{
    PoolOperatingConfiguration config;
    if (!poolConfigurationSvc_ || !poolConfigurationSvc_->getOperatingConfiguration ||
        !poolConfigurationSvc_->getOperatingConfiguration(poolConfigurationSvc_->ctx, &config) ||
        !config.available) return;
    // In Auto and Winter, name what keeps the equipment in its present state.
    if (config.operatingMode != PoolOperatingMode::Manual && explainAutomaticControl_(slot, on, config, why)) return;
    switch (config.operatingMode) {
        case PoolOperatingMode::Automatic: why.reason = PoolRefusal::AutoMode; break;
        case PoolOperatingMode::Winter: why.reason = PoolRefusal::WinterMode; break;
        // Manual is selected but the controller has not applied it yet.
        case PoolOperatingMode::Manual: why.reason = PoolRefusal::ControlNotReady; break;
    }
}

bool PoolDeviceModule::explainAutomaticControl_(uint8_t slot, bool on, const PoolOperatingConfiguration& config,
                                                PoolRefusalDetail& why) const
{
    PoolDeviceAssignments roles;
    if (!poolConfigurationSvc_->getDeviceAssignments ||
        !poolConfigurationSvc_->getDeviceAssignments(poolConfigurationSvc_->ctx, &roles)) return false;

    // A safety or a missing dependency explains more than the regulation does.
    PoolRefusalDetail safety;
    if (!lockState_()) return false;
    const bool allowed = overrideAllowed_(slot, on, safety);
    unlockState_();
    if (!allowed) {
        if (safety.reason == PoolRefusal::Controller) explainPolicyRefusal_(slot, on, safety);
        if (safety.reason != PoolRefusal::Controller) { why = safety; return true; }
    }

    const auto found = [&why](PoolRefusal reason, float value = NAN, float limit = NAN) {
        why.reason = reason; why.value = value; why.limit = limit;
        return true;
    };
    float value = 0;
    if (slot == roles.filtration) {
        double start = 0, stop = 0, winterStart = 0;
        const time_t utc = time_t(overrideUtc_());
        struct tm local{};
        if (utc && localtime_r(&utc, &local) && readPoolConfig_("poollogic/filtration", "filtr_start_clc", start) &&
            readPoolConfig_("poollogic/filtration", "filtr_stop_clc", stop)) {
            const bool inside = start <= stop ? local.tm_hour >= start && local.tm_hour < stop
                                              : local.tm_hour >= start || local.tm_hour < stop;
            if (on && !inside) return found(PoolRefusal::FiltrationOffSchedule, float(start), float(stop));
            if (!on && inside) return found(PoolRefusal::FiltrationScheduled, float(start), float(stop));
        }
        if (on) return false;
        if (config.operatingMode == PoolOperatingMode::Winter && readPoolAnalog_("air_temp_io_id", value) &&
            readPoolConfig_("poollogic/safety", "winter_start_t", winterStart) && value < winterStart)
            return found(PoolRefusal::WinterCold, value, float(winterStart));
        // Outside the schedule, a running treatment or heater needs circulation.
        if (!lockState_()) return false;
        for (uint8_t user : {roles.heater, roles.disinfectionPump, roles.chlorineGenerator}) {
            if (user >= POOL_DEVICE_MAX || user == slot || !slots_[user].used || !slots_[user].actualOn) continue;
            setDependencyRefusal_(&why, PoolRefusal::FiltrationNeeded, slots_[user]);
            unlockState_();
            return true;
        }
        unlockState_();
        return false;
    }
    if (config.operatingMode != PoolOperatingMode::Automatic) return false;
    if (slot == roles.phPump && config.phAutoMode && config.phSetpointValid && readPoolAnalog_("ph_io_id", value))
        return found(PoolRefusal::PhRegulation, value, config.phSetpoint);
    if ((slot == roles.disinfectionPump || slot == roles.chlorineGenerator) && config.orpAutoMode &&
        config.orpSetpointValid && readPoolAnalog_("dis_io_id", value))
        return found(PoolRefusal::OrpRegulation, roundf(value), config.orpSetpointMv);
    if (slot == roles.heater && config.heaterAutoMode && config.heaterSetpointValid && readPoolAnalog_("wat_temp_io_id", value))
        return found(PoolRefusal::HeaterRegulation, roundf(value * 10.0f) / 10.0f, config.heaterSetpointC);
    if (slot == roles.robot) return found(PoolRefusal::RobotProgram);
    return false;
}

void PoolDeviceModule::explainPolicyRefusal_(uint8_t slot, bool on, PoolRefusalDetail& why) const
{
    if (!on) {
        // The controller only ever holds an equipment ON against freezing.
        why.reason = PoolRefusal::FreezeProtection;
        return;
    }
    PoolDeviceAssignments roles;
    if (!poolConfigurationSvc_ || !poolConfigurationSvc_->getDeviceAssignments ||
        !poolConfigurationSvc_->getDeviceAssignments(poolConfigurationSvc_->ctx, &roles)) return;
    (void)explainRoleRefusal_(slot, roles, why);
}

bool PoolDeviceModule::explainRoleRefusal_(uint8_t slot, const PoolDeviceAssignments& roles,
                                           PoolRefusalDetail& why) const
{
    const auto found = [&why](PoolRefusal reason) { why.reason = reason; return true; };
    const auto alarm = [this](AlarmId id) {
        return alarmSvc_ && alarmSvc_->isActive && alarmSvc_->isActive(alarmSvc_->ctx, id);
    };
    const bool pressureRole = slot == roles.filtration || slot == roles.robot || slot == roles.chlorineGenerator ||
        slot == roles.heater || slot == roles.phPump || slot == roles.disinfectionPump;
    if (pressureRole && alarm(AlarmId::PoolPsiHigh)) return found(PoolRefusal::PressureHigh);
    if (pressureRole && alarm(AlarmId::PoolPsiLow)) return found(PoolRefusal::PressureLow);

    float value = 0;
    if (slot == roles.phPump) {
        if (alarm(AlarmId::PoolPhTankLow)) return found(PoolRefusal::PhTankLow);
        if (!readPoolAnalog_("ph_io_id", value)) return found(PoolRefusal::PhUnavailable);
    }
    if (slot == roles.disinfectionPump) {
        if (alarm(AlarmId::PoolChlorineTankLow)) return found(PoolRefusal::DisinfectantTankLow);
        PoolCharacteristics pool;
        const bool oxygen = poolConfigurationSvc_->getCharacteristics &&
            poolConfigurationSvc_->getCharacteristics(poolConfigurationSvc_->ctx, &pool) &&
            pool.disinfectionMethod == PoolDisinfectionMethod::ActiveOxygen;
        if (!readPoolAnalog_(oxygen ? "wat_temp_io_id" : "dis_io_id", value))
            return found(oxygen ? PoolRefusal::WaterTempUnavailable : PoolRefusal::OrpUnavailable);
    }
    if (slot == roles.chlorineGenerator) {
        if (!readPoolAnalog_("wat_temp_io_id", value)) return found(PoolRefusal::WaterTempUnavailable);
        double minimum = 0;
        if (readPoolConfig_("poollogic/swg", "secure_elec_t", minimum) && !(value >= float(minimum))) {
            why.value = roundf(value * 10.0f) / 10.0f;
            why.limit = float(minimum);
            return found(PoolRefusal::WaterTooCold);
        }
    }
    if (slot == roles.heater) {
        if (!readPoolAnalog_("wat_temp_io_id", value) || !isfinite(value))
            return found(PoolRefusal::WaterTempUnavailable);
        // Pressure and validity are excluded: only the age of the sample remains.
        return found(PoolRefusal::WaterTempStale);
    }
    if (slot == roles.filling) {
        double id = 0;
        uint8_t low = 0;
        if (!ioSvc_ || !ioSvc_->readDigital || !readPoolConfig_("poollogic/sensors", "pool_lvl_io_id", id) ||
            ioSvc_->readDigital(ioSvc_->ctx, IoId(id), &low, nullptr, nullptr) != IO_OK)
            return found(PoolRefusal::LevelUnavailable);
        // A low level with a refused filling leaves only the maximum filling time.
        return found(low ? PoolRefusal::FillTimeout : PoolRefusal::LevelSufficient);
    }
    return false;
}
