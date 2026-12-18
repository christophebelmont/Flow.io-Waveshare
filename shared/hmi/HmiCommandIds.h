#pragma once
// Single source of truth: wire HMI command IDs on ESP32 and ESP32-S3.
// IDs 6 and 7 are intentionally retired; do not repurpose them.
#include <stdint.h>

enum class HmiCommandId : uint8_t {
    None = 0,
    HomeFiltrationSet = 1,
    HomeOperatingModeSet = 2,
    HomeSyncRequest = 3,
    HomeFiltrationToggle = 4,
    HomeOperatingModeCycle = 5,
    // Command ids 6 and 7 (independent ORP/pH auto) are retired.
    HomeWinterModeSelect = 8,
    HomeLightsToggle = 9,
    HomeRobotToggle = 10,
    HomeConfigOpen = 11,
    HomePhPumpSet = 12,
    HomeOrpPumpSet = 13,
    HomePhPumpToggle = 14,
    HomeOrpPumpToggle = 15,
    DisplayWifiFactoryReset = 16,
    HomeHeaterToggle = 17,     // Nextion action 0x11, honours pooldevice safety
    HomeAnimCapabilities = 18, // Nextion action 0x12, opt-in telemetry only
    HomeFillingToggle = 19,    // Anim water-pipe valve, action 0x13; safety enforced by PoolLogic
    HomeForceStatus = 20,
    HomeForceRequest = 21,
    CalibrationStatus = 22,    // Probe calibration page: read-only poll
    CalibrationRequest = 23,   // HmiCalibrationProtocol operation, optional reference text
};

static_assert((uint8_t)HmiCommandId::HomeOperatingModeSet == 2, "UDP command 2 changed");
static_assert((uint8_t)HmiCommandId::HomeOperatingModeCycle == 5, "UDP command 5 changed");
static_assert((uint8_t)HmiCommandId::HomeWinterModeSelect == 8, "UDP command 8 changed");
static_assert((uint8_t)HmiCommandId::DisplayWifiFactoryReset == 16, "UDP command 16 changed");
