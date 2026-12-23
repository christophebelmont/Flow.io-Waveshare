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
#include "Core/SpiRamJsonDocument.h"
#include "Core/SpiRamObject.h"
#include <array>
#include <time.h>

namespace {
constexpr const char* HeatState = "rt/poollogic/heat_assist";
constexpr const char* PhState = "rt/poollogic/ph";
constexpr const char* OrpState = "rt/poollogic/orp";
constexpr const char* DisinfectionState = "rt/poollogic/disinfection";
float minutesLeft(uint32_t ms) { return float((ms + 59999U) / 60000U); }

/** Causes published by the controller, by their wire identifier. */
struct PublishedCause { const char* name; PoolRefusal reason; };
PoolRefusal publishedCause(const PublishedCause* causes, size_t count, const char* name)
{
    for (size_t i = 0; i < count; ++i) if (!strcmp(causes[i].name, name)) return causes[i].reason;
    return PoolRefusal::None;
}
constexpr PublishedCause HeatCauses[] = {
    {"DISABLED", PoolRefusal::AutomationOff}, {"PSI_BLOCKED", PoolRefusal::Controller},
    {"SETPOINT_INVALID", PoolRefusal::SetpointInvalid}, {"TEMP_UNAVAILABLE", PoolRefusal::WaterTempUnavailable},
    {"PROBE_WAIT_ADAPTIVE", PoolRefusal::ProbeWait}, {"PROBE_RUNNING", PoolRefusal::ProbeRunning},
    {"HEATING", PoolRefusal::HeatingRunning},
};
constexpr PublishedCause OxygenCauses[] = {
    {"none", PoolRefusal::OxygenNotDue}, {"inactive", PoolRefusal::AutomationOff},
    {"time_unsynced", PoolRefusal::ClockUnset}, {"tank_low", PoolRefusal::DisinfectantTankLow},
    {"flow_invalid", PoolRefusal::OxygenFlow}, {"filtration_wait", PoolRefusal::CirculationDelay},
    {"pump_service", PoolRefusal::DriverNotReady}, {"config", PoolRefusal::OxygenConfig},
};
constexpr double SwgOrpControl = 0; // Stored value of poollogic/swg swg_control_mode.
}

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
        c->found = v.type != ConfigReadValue::Type::Text;
        c->value = v.type == ConfigReadValue::Type::Real ? v.real :
            v.type == ConfigReadValue::Type::Boolean ? double(v.boolean) : double(v.integer);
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

bool PoolDeviceModule::readControllerState_(const char* suffix, JsonDocument& out) const
{
    if (!controllerStates_) return false;
    auto text = makeSpiRamObject<std::array<char, 768>>();
    if (!text) return false;
    for (uint16_t i = 0; i < controllerStates_->runtimeSnapshotCount(); ++i) {
        const char* published = controllerStates_->runtimeSnapshotSuffix(i);
        uint32_t stamp = 0;
        if (!published || strcmp(published, suffix)) continue;
        return controllerStates_->buildRuntimeSnapshot(i, text->data(), text->size(), stamp) &&
            !deserializeJson(out, static_cast<const char*>(text->data()));
    }
    return false;
}

void PoolDeviceModule::explainDosing_(const char* state, PoolRefusalDetail& why) const
{
    // The regulator doses during the first part of each window, then waits for the next one.
    SpiRamJsonDocument pid(1536);
    if (!readControllerState_(state, pid) || !pid["en"].as<bool>() || pid["in"].isNull()) return;
    const uint32_t onMs = pid["on"] | 0U, elapsedMs = pid["we"] | 0U, windowMs = pid["w"] | 0U;
    if (!onMs) {
        why.reason = PoolRefusal::DoseTooSmall;
        why.value = pid["in"]; why.limit = pid["sp"];
    } else if (elapsedMs >= onMs && windowMs > elapsedMs) {
        why.reason = PoolRefusal::DosePause;
        why.value = minutesLeft(windowMs - elapsedMs);
    }
}

void PoolDeviceModule::explainOxygen_(uint32_t circulationMin, PoolRefusalDetail& why) const
{
    SpiRamJsonDocument doc(1024);
    if (!readControllerState_(DisinfectionState, doc)) return;
    const JsonObjectConst o2 = doc["o2"];
    const PoolRefusal cause = publishedCause(OxygenCauses, sizeof(OxygenCauses) / sizeof(OxygenCauses[0]), o2["block_s"] | "");
    // Nothing blocks a pending dose: the pump is about to start.
    if (cause == PoolRefusal::None || (cause == PoolRefusal::OxygenNotDue && (o2["pending_ml"] | 0.0f) > 0.0f)) return;
    why.reason = cause;
    double required = 0;
    if (cause == PoolRefusal::CirculationDelay && readPoolConfig_("poollogic/o2", "min_filter_run_min", required)) {
        why.value = float(circulationMin);
        why.limit = float(required);
    }
}

void PoolDeviceModule::explainManualRefusal_(uint8_t slot, bool on, PoolRefusalDetail& why) const
{
    if (!lockState_()) return;
    const bool started = runtimeReady_ && writesEnabled_;
    const bool applied = slots_[slot].overridePolicy.ready;
    unlockState_();
    if (!started || !applied) {
        why.reason = started ? PoolRefusal::ControlNotReady : PoolRefusal::Starting;
        return;
    }
    PoolOperatingConfiguration config;
    if (!poolConfigurationSvc_ || !poolConfigurationSvc_->getOperatingConfiguration ||
        !poolConfigurationSvc_->getOperatingConfiguration(poolConfigurationSvc_->ctx, &config) ||
        !config.available) return;
    // Manual is selected but the controller has not applied it yet.
    if (config.operatingMode == PoolOperatingMode::Manual) why.reason = PoolRefusal::ControlNotReady;
    else explainAutomaticControl_(slot, on, config, why);
}

void PoolDeviceModule::explainAutomaticControl_(uint8_t slot, bool on, const PoolOperatingConfiguration& config,
                                                PoolRefusalDetail& why) const
{
    using R = PoolRefusal;
    PoolDeviceAssignments roles;
    if (!poolConfigurationSvc_->getDeviceAssignments ||
        !poolConfigurationSvc_->getDeviceAssignments(poolConfigurationSvc_->ctx, &roles)) return;

    // A safety or a stopped dependency comes before the automatic program.
    PoolRefusalDetail safety;
    if (!lockState_()) return;
    const bool allowed = overrideAllowed_(slot, on, safety);
    const bool circulating = roles.filtration < POOL_DEVICE_MAX && slots_[roles.filtration].actualOn;
    const uint32_t circulationMin = circulating
        ? uint32_t(millis() - slots_[roles.filtration].actualOnSinceMs) / 60000U : 0U;
    PoolRefusalDetail served;
    for (uint8_t user : {roles.heater, roles.disinfectionPump, roles.chlorineGenerator}) {
        if (user >= POOL_DEVICE_MAX || user == slot || !slots_[user].used || !slots_[user].actualOn) continue;
        setDependencyRefusal_(&served, R::FiltrationNeeded, user);
        break;
    }
    unlockState_();
    SpiRamJsonDocument heat(512);
    const R heating = (slot == roles.heater || slot == roles.filtration) && readControllerState_(HeatState, heat)
        ? publishedCause(HeatCauses, sizeof(HeatCauses) / sizeof(HeatCauses[0]), heat["ri"] | "") : R::None;
    PoolCharacteristics pool;
    if (poolConfigurationSvc_->getCharacteristics)
        (void)poolConfigurationSvc_->getCharacteristics(poolConfigurationSvc_->ctx, &pool);
    const bool oxygen = pool.disinfectionMethod == PoolDisinfectionMethod::ActiveOxygen;
    if (!allowed) {
        if (safety.reason == R::Controller) explainPolicyRefusal_(slot, on, safety);
        why = safety;
        if (safety.reason != R::DependencyOff) return;
        // These two start the filtration themselves: say what they wait for, not that it is stopped.
        if (slot == roles.heater && heating == R::ProbeWait) {
            why = PoolRefusalDetail{};
            why.reason = heating;
            why.value = minutesLeft(heat["irm"] | 0U);
        } else if (slot == roles.disinfectionPump && oxygen) {
            PoolRefusalDetail dose;
            explainOxygen_(circulationMin, dose);
            if (dose.reason != R::None && dose.reason != R::CirculationDelay) why = dose;
        }
        return;
    }

    const auto because = [&why](R reason, float value = NAN, float limit = NAN) {
        why.reason = reason; why.value = value; why.limit = limit;
    };
    const time_t utc = time_t(overrideUtc_());
    struct tm local{};
    const bool clock = utc && localtime_r(&utc, &local);
    float value = 0;
    if (slot == roles.filtration) {
        double start = 0, stop = 0, cold = 0;
        if (!clock) return because(R::ClockUnset);
        if (!readPoolConfig_("poollogic/filtration", "filtr_start_clc", start) ||
            !readPoolConfig_("poollogic/filtration", "filtr_stop_clc", stop)) return;
        const bool inside = start <= stop ? local.tm_hour >= start && local.tm_hour < stop
                                          : local.tm_hour >= start || local.tm_hour < stop;
        if (on) return inside ? because(R::NoObstacle) : because(R::FiltrationOffSchedule, float(start), float(stop));
        if (inside) return because(R::FiltrationInSchedule, float(start), float(stop));
        if (config.operatingMode == PoolOperatingMode::Winter && readPoolAnalog_("air_temp_io_id", value) &&
            readPoolConfig_("poollogic/safety", "winter_start_t", cold) && value < cold)
            return because(R::WinterCold, value, float(cold));
        if (served.reason != R::None) { why = served; return; }
        if (heating == R::ProbeRunning) return because(R::FiltrationForProbe, minutesLeft(heat["prm"] | 0U));
        SpiRamJsonDocument dose(1024);
        if (oxygen && readControllerState_(DisinfectionState, dose) && (dose["o2"]["pending_ml"] | 0.0f) > 0.0f)
            return because(R::FiltrationForOxygen);
        return because(R::CycleRunning);
    }
    if (!on) {
        if (slot == roles.heater && readPoolAnalog_("wat_temp_io_id", value))
            return because(R::HeatingRunning, roundf(value * 10.0f) / 10.0f, config.heaterSetpointC);
        if (slot == roles.phPump && readPoolAnalog_("ph_io_id", value))
            return because(R::DosingRunning, value, config.phSetpoint);
        if (slot == roles.disinfectionPump && !oxygen && readPoolAnalog_("dis_io_id", value))
            return because(R::DosingRunning, roundf(value), config.orpSetpointMv);
        if (slot == roles.robot) return because(R::RobotRunning);
        return because(slot == roles.filling ? R::FillingRunning : R::CycleRunning);
    }
    if (config.operatingMode == PoolOperatingMode::Winter) return because(R::WinterStopped);

    // True, with the reason set, while the water has not circulated long enough.
    const auto circulationPending = [&](const char* module, const char* key, double required) {
        if (key && !readPoolConfig_(module, key, required)) return false;
        if (circulationMin >= required) return false;
        because(R::CirculationDelay, float(circulationMin), float(required));
        return true;
    };
    if (slot == roles.heater) {
        if (!config.heaterAutoMode) return because(R::AutomationOff);
        if (heating == R::ProbeRunning) return because(heating, minutesLeft(heat["prm"] | 0U));
        if (heating == R::HeatingRunning) return because(R::NoObstacle);
        if (heating != R::None && heating != R::ProbeWait && heating != R::Controller) return because(heating);
        // One published state covers both cases below: the water sample is trusted
        // after 5 min of circulation, and heating restarts 0.3 °C below the setpoint.
        if (circulationPending(nullptr, nullptr, 5)) return;
        const float restart = config.heaterSetpointC - 0.3f;
        if (readPoolAnalog_("wat_temp_io_id", value) && value > restart) return because(R::HeaterReached, value, restart);
    } else if (slot == roles.phPump) {
        if (!config.phAutoMode) return because(R::AutomationOff);
        if (circulationPending("poollogic/regulation", "dly_pid_min", 0)) return;
        if (readPoolAnalog_("ph_io_id", value) && (config.phCorrection == PoolPhCorrection::Plus
                ? value >= config.phSetpoint : value <= config.phSetpoint))
            return because(R::PhReached, value, config.phSetpoint);
        because(R::NoObstacle);
        return explainDosing_(PhState, why);
    } else if (slot == roles.chlorineGenerator) {
        double byOrp = 0;
        if (pool.disinfectionMethod != PoolDisinfectionMethod::SaltElectrolysis) return because(R::AutomationOff);
        if (circulationPending("poollogic/swg", "dly_electro_min", 0)) return;
        const float restart = config.orpSetpointMv * 0.9f;
        if (readPoolConfig_("poollogic/swg", "swg_control_mode", byOrp) && byOrp == SwgOrpControl &&
            readPoolAnalog_("dis_io_id", value) && value > restart) return because(R::OrpReached, value, restart);
    } else if (slot == roles.disinfectionPump) {
        if (pool.disinfectionMethod == PoolDisinfectionMethod::ChlorineBromine) {
            if (circulationPending("poollogic/regulation", "dly_pid_min", 0)) return;
            if (readPoolAnalog_("dis_io_id", value) && value >= config.orpSetpointMv)
                return because(R::OrpReached, value, config.orpSetpointMv);
            because(R::NoObstacle);
            return explainDosing_(OrpState, why);
        }
        if (!oxygen) return because(R::AutomationOff);
        because(R::NoObstacle);
        return explainOxygen_(circulationMin, why);
    } else if (slot == roles.robot) {
        double planned = 0, duration = 0;
        char day[16];
        if (!clock) return because(R::ClockUnset);
        snprintf(day, sizeof(day), "robot_day_%d", (local.tm_wday + 6) % 7 + 1);
        if (readPoolConfig_("poollogic/robot", "robot_dur_min", duration) && duration == 0) return because(R::AutomationOff);
        if (readPoolConfig_("poollogic/robot", day, planned) && planned == 0) return because(R::RobotNotToday);
        if (circulationPending("poollogic/robot", "robot_delay_min", 0)) return;
        return because(R::RobotDone);
    }
    because(R::NoObstacle);
}

PoolRefusalDetail PoolDeviceModule::explainStopped_(uint8_t slot) const
{
    PoolRefusalDetail why;
    if (!lockState_()) return why;
    const auto& s = slots_[slot];
    if (!s.used || !s.def.enabled) why.reason = PoolRefusal::Disabled;
    else if (!s.driverReady) why.reason = PoolRefusal::DriverNotReady;
    else (void)overrideAllowed_(slot, true, why);
    unlockState_();
    if (why.reason == PoolRefusal::Controller) explainPolicyRefusal_(slot, true, why);
    PoolOperatingConfiguration config;
    // Under automatic control the program itself may keep the equipment stopped.
    if (why.reason == PoolRefusal::None && poolConfigurationSvc_ && poolConfigurationSvc_->getOperatingConfiguration &&
        poolConfigurationSvc_->getOperatingConfiguration(poolConfigurationSvc_->ctx, &config) &&
        config.available && config.operatingMode != PoolOperatingMode::Manual)
        explainAutomaticControl_(slot, true, config, why);
    return why;
}

void PoolDeviceModule::followRefusalCause_(PoolRefusalDetail& why) const
{
    // A stopped or blocked equipment has its own cause: go back to the first one.
    PoolRefusalDetail step = why;
    for (uint8_t depth = 0; depth < POOL_DEVICE_MAX && step.parent < POOL_DEVICE_MAX &&
         (step.reason == PoolRefusal::DependencyOff || step.reason == PoolRefusal::DependencyBlocked); ++depth) {
        step = explainStopped_(step.parent);
        if (step.reason == PoolRefusal::None || step.reason == PoolRefusal::NoObstacle ||
            step.reason == PoolRefusal::Controller) return;
        why.cause = step;
    }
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
