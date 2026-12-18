#pragma once
/** @brief Shared HMI events and home-state bit assignments, same on both CPUs. */
#include <stdint.h>
#include "HmiCommandIds.h"

enum class HmiEventType : uint8_t {
    None = 0,
    Home = 1,
    Back = 2,
    Validate = 3,
    NextPage = 4,
    PrevPage = 5,
    RowActivate = 6,
    RowToggle = 7,
    RowCycle = 8,
    RowSetText = 9,
    RowSetSlider = 10,
    RowEdit = 11,
    Command = 12,
    Page = 13,
    ConfigEnter = 14,
    ConfigExit = 15,
    DisplaySleep = 16,
    DisplayWake = 17
};


struct HmiEvent {
    HmiEventType type = HmiEventType::None;
    HmiCommandId command = HmiCommandId::None;
    uint32_t contextRef = 0U; // Optional context token for config page enter.
    uint8_t pageId = 0xFFU;   // Optional page code for PAGE/ConfigEnter/ConfigExit events.
    uint8_t row = 0;
    uint8_t value = 0;
    int8_t direction = 1;
    float sliderValue = 0.0f;
    char text[48]{};
};

struct NextionV2NeedlePublish {
    bool ph = false;
    bool orp = false;
    bool psi = false;
    int8_t phNeedle = 0;
    int8_t orpNeedle = 0;
    uint8_t psiNeedle = 0;
};

enum class HmiHomeTextField : uint8_t {
    WaterTemp = 0,
    AirTemp = 1,
    Ph = 2,
    Orp = 3,
    Time = 4,
    Date = 5,
    ErrorMessage = 6,
    DayText = 7,
    MonthText = 8,
    // Anim-only optional Home telemetry. Never renumber legacy UDP v7 fields.
    PressureBar = 9,
    WaterTotalM3 = 10,
    TankPhPercent = 11,
    TankTreatmentPercent = 12,
    WeatherCode = 13,
    FlowM3H = 14,
    FiltrationRpm = 15,
    PacSetpointC = 16,
    WaterCounterIndex = 17,  // Mode-1 calibrated total in whole litres
    ForceStatus = 18, // Opt-in via HomeForceStatus on the new common HMI.
    // Sent only in reply to CalibrationStatus/CalibrationRequest.
    CalibrationLive = 19,
    CalibrationCurrent = 20,
    CalibrationMeasure1 = 21,
    CalibrationReference1 = 22,
    CalibrationMeasure2 = 23,
    CalibrationReference2 = 24,
    CalibrationNew = 25,
    CalibrationState = 26,
};

enum class HmiHomeGaugeField : uint8_t {
    PhPercent = 0,
    OrpPercent = 1,
};

enum : uint8_t {
    HMI_HOME_STATE_FILTER_PUMP_ON = 0,
    HMI_HOME_STATE_PH_PUMP_ON = 1,
    HMI_HOME_STATE_ORP_PUMP_ON = 2,
    HMI_HOME_STATE_AUTO_MODE = 3,
    HMI_HOME_STATE_PH_AUTO_MODE = 4,
    HMI_HOME_STATE_ORP_AUTO_MODE = 5,
    HMI_HOME_STATE_WINTER_MODE = 6,
    HMI_HOME_STATE_WIFI_READY = 7,
    HMI_HOME_STATE_MQTT_READY = 8,
    HMI_HOME_STATE_ROBOT_ON = 9,
    HMI_HOME_STATE_LIGHTS_ON = 10,
    HMI_HOME_STATE_HEATER_ON = 11,
    HMI_HOME_STATE_FILLING_ON = 12,
    // Reserved high bit; 5/7-inch dual-Home TFTs select Anim with this bit.
    // Existing Origin/3.5 TFTs ignore it; RSSI (16..18) and pool modes are unchanged.
    HMI_HOME_STATE_ANIM_SKIN = 23,
};

enum : uint8_t {
    HMI_HOME_ALARM_WATER_LEVEL_LOW = 0,
    HMI_HOME_ALARM_PH_TANK_LOW = 1,
    HMI_HOME_ALARM_CHLORINE_TANK_LOW = 2,
    HMI_HOME_ALARM_PH_PUMP_RUNTIME = 3,
    HMI_HOME_ALARM_ORP_PUMP_RUNTIME = 4,
    HMI_HOME_ALARM_PSI = 5,
};

