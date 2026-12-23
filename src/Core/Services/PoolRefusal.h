#pragma once
/**
 * @file PoolRefusal.h
 * @brief Why an equipment command was refused. Display only: never used to authorize an action.
 */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum class PoolRefusal : uint8_t {
    None,
    // Automatic control: what holds the equipment in its present state.
    FiltrationOffSchedule,
    FiltrationInSchedule,
    WinterCold,
    FiltrationNeeded,
    CycleRunning,
    WinterStopped,
    AutomationOff,
    CirculationDelay,
    PhReached,
    OrpReached,
    HeaterReached,
    RobotNotToday,
    RobotDone,
    NoObstacle,
    HeatingRunning,
    DosingRunning,
    RobotRunning,
    FillingRunning,
    FiltrationForProbe,
    FiltrationForOxygen,
    ProbeRunning,
    ProbeWait,
    SetpointInvalid,
    DosePause,
    DoseTooSmall,
    OxygenNotDue,
    OxygenFlow,
    OxygenConfig,
    ControlNotReady, Starting, Busy,
    PressureHigh, PressureLow, FreezeProtection,
    PhTankLow, DisinfectantTankLow, PhUnavailable, OrpUnavailable,
    WaterTempUnavailable, WaterTempStale, WaterTooCold,
    LevelUnavailable, LevelSufficient, FillTimeout,
    DependencyOff, DependencySlow, DependencyFault, DependencyUnconfirmed,
    DependencyDisabled, DependencyBlocked, DependencyInvalid,
    HeaterNoFlow, HeaterFlowFault,
    DailyLimit, Disabled, DriverNotReady, DeviceFault, FeedbackStale, CommunicationLost,
    Unsupported, ClockUnset, SavePending, SaveFailed,
    Controller, // Refused by the pool controller, for a cause that nothing published explains.
    Count
};

/** Stable wire identifiers, in enum order. They are also the Web translation keys. */
inline constexpr const char* kPoolRefusalNames[] = {
    "none",
    "filtration_off_schedule",
    "filtration_in_schedule",
    "winter_cold",
    "filtration_needed",
    "cycle_running",
    "winter_stopped",
    "automation_off",
    "circulation_delay",
    "ph_reached",
    "orp_reached",
    "heater_reached",
    "robot_not_today",
    "robot_done",
    "no_obstacle",
    "heating_running",
    "dosing_running",
    "robot_running",
    "filling_running",
    "filtration_for_probe",
    "filtration_for_oxygen",
    "probe_running",
    "probe_wait",
    "setpoint_invalid",
    "dose_pause",
    "dose_too_small",
    "oxygen_not_due",
    "oxygen_flow",
    "oxygen_config",
    "control_not_ready", "starting", "busy",
    "pressure_high", "pressure_low", "freeze_protection",
    "ph_tank_low", "disinfectant_tank_low", "ph_unavailable", "orp_unavailable",
    "water_temp_unavailable", "water_temp_stale", "water_too_cold",
    "level_unavailable", "level_sufficient", "fill_timeout",
    "dependency_off", "dependency_slow", "dependency_fault", "dependency_unconfirmed",
    "dependency_disabled", "dependency_blocked", "dependency_invalid",
    "heater_no_flow", "heater_flow_fault",
    "daily_limit", "disabled", "driver_not_ready", "device_fault", "feedback_stale", "communication_lost",
    "unsupported", "clock_unset", "save_pending", "save_failed",
    "controller",
};
static_assert(sizeof(kPoolRefusalNames) / sizeof(kPoolRefusalNames[0]) == size_t(PoolRefusal::Count),
              "Every refusal needs one wire identifier");

inline const char* poolRefusalName(PoolRefusal reason)
{
    return reason < PoolRefusal::Count ? kPoolRefusalNames[size_t(reason)] : kPoolRefusalNames[0];
}

inline PoolRefusal poolRefusalFromName(const char* name)
{
    for (uint8_t i = 1; name && i < uint8_t(PoolRefusal::Count); ++i)
        if (!strcmp(name, kPoolRefusalNames[i])) return PoolRefusal(i);
    return PoolRefusal::None;
}

struct PoolRefusalFact {
    PoolRefusal reason = PoolRefusal::None;
    char device[24] = {0};  // Other equipment responsible for the refusal.
    float value = NAN;      // Measurement and configured limit, when the reason compares them.
    float limit = NAN;
};

/** The obstacle, and what is ultimately behind it when the obstacle is another equipment. */
struct PoolRefusalDetail : PoolRefusalFact {
    uint8_t parent = UINT8_MAX; // Slot of `device`.
    PoolRefusalFact cause;
};
