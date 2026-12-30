#pragma once
/**
 * @file PoolLogicModule.h
 * @brief Pool business orchestration based on scheduler windows and sensor conditions.
 *
 * Public facade only. The implementation is split across Lifecycle / Scheduler /
 * Control / Runtime / Commands translation units.
 */

#include "Core/Module.h"
#include <freertos/semphr.h>
#include "Core/RuntimeUi.h"
#include "Modules/Network/MQTTModule/MqttConfigRouteProducer.h"
#include "Core/RuntimeSnapshotProvider.h"
#include "Core/ConfigTypes.h"
#include "Core/NvsKeys.h"
#include "Core/Services/Services.h"
#include "Domain/Pool/PoolDefaults.h"
#include "Domain/Pool/PoolIds.h"

/** @brief Event ids owned by PoolLogicModule. */
constexpr uint16_t POOLLOGIC_EVENT_DAILY_RECALC = 0x2101;
constexpr uint16_t POOLLOGIC_EVENT_FILTRATION_WINDOW = 0x2102;

class PoolLogicModule : public Module, public IRuntimeSnapshotProvider, public IRuntimeUiValueProvider {
public:
    static constexpr ModuleId contractId() { return ModuleId::PoolLogic; }
    ModuleId moduleId() const override { return contractId(); }
    ModuleId runtimeUiProviderModuleId() const override { return moduleId(); }
    const char* taskName() const override { return "poollogic"; }
    BaseType_t taskCore() const override { return 1; }
    TaskTimingContract taskTiming() const override { return {TaskCadence::Periodic, 50000U}; }
    uint8_t taskCount() const override { return 1; }

    static constexpr uint8_t contractDependencyCount(bool = false) { return 7; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        if (i == 1) return ModuleId::EventBus;
        if (i == 2) return ModuleId::Time;
        if (i == 3) return ModuleId::Io;
        if (i == 4) return ModuleId::PoolDevice;
        if (i == 5) return ModuleId::Command;
        if (i == 6) return ModuleId::Alarm;
        return ModuleId::Unknown;
    }

    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void onConfigLoaded(ConfigStore& cfg, ServiceRegistry& services) override;
    void loop() override;
    // Measured high-water: 536 bytes left of 4096 (log 2026-12-25); +1 KiB margin.
    uint16_t taskStackSize() const override { return 5120; }
    uint32_t startDelayMs() const override {
        return 8000U;
    }
    uint16_t runtimeSnapshotCount() const override;
    const char* runtimeSnapshotSuffix(uint16_t idx) const override;
    RuntimeRouteClass runtimeSnapshotClass(uint16_t idx) const override;
    bool runtimeSnapshotAffectsKey(uint16_t idx, DataKey key) const override;
    bool buildRuntimeSnapshot(uint16_t idx, char* out, size_t len, uint32_t& maxTsOut) const override;
    bool writeRuntimeUiValue(uint8_t valueId, IRuntimeUiWriter& writer) const override;
    static MqttBuildResult buildCfgBaseStatic_(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx);

private:
    enum RuntimeUiValueId : uint8_t {
        RuntimeUiOperatingMode = 1,
    };

    enum DisinfectionType : uint8_t {
        DisinfectionChlorineBromine = 0,
        DisinfectionSwg = 1,
        DisinfectionActiveOxygen = 2,
        DisinfectionDisabled = 3,
    };

    enum SwgControlMode : uint8_t {
        SwgControlOrp = 0,
        SwgControlContinuous = 1,
    };

    enum O2ProtocolState : uint8_t {
        O2ProtocolIdle = 0,
        O2ProtocolPending = 1,
        O2ProtocolDosing = 2,
        O2ProtocolBlocked = 3,
    };

    enum O2BlockReason : uint8_t {
        O2BlockNone = 0,
        O2BlockInactive = 1,
        O2BlockTimeUnsynced = 2,
        O2BlockPsi = 3,
        O2BlockTankLow = 4,
        O2BlockFlowInvalid = 5,
        O2BlockFiltrationWait = 6,
        O2BlockPumpService = 7,
        O2BlockPumpBlocked = 8,
        O2BlockConfig = 9,
    };

    struct DeviceFsm {
        bool known = false;
        bool on = false;
        bool lastDesired = false;
        uint32_t stateSinceMs = 0;
        uint32_t lastCmdMs = 0;
        // The service can reject ON while dependencies initialize. Retry
        // rejected (never accepted) commands, not confirmed RS485 targets.
        bool rejectedSubmissionPending = false;
    };

    // Edge-oriented trace of a boolean mode: records when the value last
    // changed so the UI can display how long the current state has been held.
    struct ModeStateTrace {
        bool known = false;
        bool value = false;
        uint32_t sinceMs = 0;
    };

    struct TemporalPidState {
        bool initialized = false;
        bool sampleValid = false;
        bool lastDemandOn = false;
        uint32_t windowStartMs = 0;
        uint32_t lastComputeMs = 0;
        uint32_t sampleTsMs = 0;
        uint32_t outputOnMs = 0;
        uint32_t runtimeTsMs = 0;
        float sampleInput = 0.0f;
        float sampleSetpoint = 0.0f;
        float sampleError = 0.0f;
        float integral = 0.0f;
        float prevError = 0.0f;
        float lastError = 0.0f;
    };

    enum class HeatAssistReason : uint8_t {
        Disabled = 0,
        ManualMode,
        WinterMode,
        PsiBlocked,
        SetpointInvalid,
        TempUnavailable,
        ProbeWait30m,
        ProbeWait20m,
        ProbeWaitAdaptive,
        ProbeRunning,
        Heating,
        IdlePumpOn,
        SetpointReached,
    };

    static constexpr uint8_t SLOT_DAILY_RECALC = 3;
    static constexpr uint8_t SLOT_FILTR_WINDOW = 4;

    static constexpr IoId IO_ID_PH_DEFAULT = ioIdFromSlot(analogInputSlot(1));
    static constexpr IoId IO_ID_ORP_DEFAULT = ioIdFromSlot(analogInputSlot(0));
    static constexpr IoId IO_ID_PSI_DEFAULT = ioIdFromSlot(analogInputSlot(2));
    static constexpr IoId IO_ID_WATER_TEMP_DEFAULT = ioIdFromSlot(analogInputSlot(4));
    static constexpr IoId IO_ID_AIR_TEMP_DEFAULT = ioIdFromSlot(analogInputSlot(5));
    static constexpr IoId IO_ID_LEVEL_DEFAULT = ioIdFromSlot(digitalInputSlot(PoolInputSlots::PoolLevel));
    static constexpr IoId IO_ID_PH_LEVEL_DEFAULT = ioIdFromSlot(digitalInputSlot(PoolInputSlots::PhLevel));
    static constexpr IoId IO_ID_CHLORINE_LEVEL_DEFAULT = ioIdFromSlot(digitalInputSlot(PoolInputSlots::ChlorineLevel));

    // ConfigStore stores bounded numeric values; all business decisions use typed accessors.
    uint8_t operatingMode_ = uint8_t(PoolOperatingMode::Manual);
    uint8_t phCorrectionType_ = uint8_t(PoolPhCorrection::Disabled);
    bool heaterAutoMode_ = false;
    ModeStateTrace autoModeTrace_{};
    ModeStateTrace winterModeTrace_{};
    ModeStateTrace phAutoModeTrace_{};
    ModeStateTrace orpAutoModeTrace_{};
    uint8_t appliedMode_ = 0xFF;
    uint8_t appliedPhCorrection_ = 0xFF;
    uint8_t appliedDisinfection_ = 0xFF;
    bool modesReady_ = false;
    uint32_t modeSinceMs_ = 0;
    PoolOperatingMode operatingMode() const { return static_cast<PoolOperatingMode>(operatingMode_); }
    PoolPhCorrection phCorrection() const { return static_cast<PoolPhCorrection>(phCorrectionType_); }
    bool filtrationAutomatic_() const { return poolFiltrationAutomatic(operatingMode()); }
    bool regulationAutomatic_() const { return poolRegulationAutomatic(operatingMode()); }
    bool winterMode_() const { return poolFrostProtection(operatingMode()); }
    bool phAutomatic_() const { return poolPhAutomatic(operatingMode(), phCorrection()); }
    bool orpAutomatic_() const { return regulationAutomatic_() && disinfectionType_ == DisinfectionChlorineBromine; }
    bool migrateModes_();
    void reconcileModes_(uint32_t nowMs);
    static bool validateModes_(void* ctx, const ConfigCandidate& candidate);
    static bool serviceManualControlAllowed_(void* ctx, uint8_t slot);
    static bool serviceSensorPublicationPolicy_(void* ctx, PoolPublishedSensor sensor,
                                                PoolSensorPublicationPolicy* out);
    bool indoorPool_ = false;
    bool automaticCoverPresent_ = false;
    bool coverClosedAtNight_ = false;
    uint8_t disinfectionType_ = DisinfectionChlorineBromine;
    uint8_t swgControlMode_ = SwgControlContinuous;

    // Schedule / filtration window from water temperature
    float waterTempLowThreshold_ = PoolDefaults::TempLow;
    float waterTempSetpoint_ = PoolDefaults::TempHigh;
    uint8_t filtrationStartMin_ = PoolDefaults::FiltrationStartMinHour;
    uint8_t filtrationStopMax_ = PoolDefaults::FiltrationStopMaxHour;
    uint8_t filtrationCalcStart_ = PoolDefaults::FiltrationStartMinHour;
    uint8_t filtrationCalcStop_ = PoolDefaults::FiltrationStopMaxHour;

    // Sensor IO ids for IOServiceV2 reads.
    IoId phIoId_ = IO_ID_PH_DEFAULT;
    IoId orpIoId_ = IO_ID_ORP_DEFAULT;
    IoId psiIoId_ = IO_ID_PSI_DEFAULT;
    IoId waterTempIoId_ = IO_ID_WATER_TEMP_DEFAULT;
    bool waterTempCirculationOnly_ = false;
    bool phCirculationOnly_ = false;
    bool orpCirculationOnly_ = false;
    IoId airTempIoId_ = IO_ID_AIR_TEMP_DEFAULT;
    IoId levelIoId_ = IO_ID_LEVEL_DEFAULT;
    IoId phLevelIoId_ = IO_ID_PH_LEVEL_DEFAULT;
    IoId chlorineLevelIoId_ = IO_ID_CHLORINE_LEVEL_DEFAULT;

    // Thresholds / delays
    float psiLowThreshold_ = 0.15f;
    float psiHighThreshold_ = 1.80f;
    float winterStartTempC_ = -2.0f;
    float freezeHoldTempC_ = 2.0f;
    float secureElectroTempC_ = 15.0f;
    float phSetpoint_ = PoolDefaults::PhSetpoint;
    float orpSetpoint_ = PoolDefaults::OrpSetpoint;
    float heaterSetpoint_ = PoolDefaults::HeaterSetpoint;
    float phKp_ = PoolDefaults::PhKp;
    float phKi_ = PoolDefaults::PhKi;
    float phKd_ = PoolDefaults::PhKd;
    float orpKp_ = PoolDefaults::OrpKp;
    float orpKi_ = PoolDefaults::OrpKi;
    float orpKd_ = PoolDefaults::OrpKd;
    int32_t phWindowMs_ = PoolDefaults::PidWindowMs;
    int32_t orpWindowMs_ = PoolDefaults::PidWindowMs;
    int32_t pidMinOnMs_ = PoolDefaults::PidMinOnMs;
    int32_t pidSampleMs_ = PoolDefaults::PidSampleMs;
    uint8_t psiStartupDelaySec_ = 60;
    uint8_t delayPidsMin_ = 5;
    uint8_t delayElectroMin_ = 10;
    bool robotWeekdays_[7]{}; // Monday first. Missing NVS entries never enable a cycle.
    uint8_t robotDelayMin_ = 30;
    uint8_t robotDurationMin_ = 120;
    uint8_t fillingMinOnSec_ = 30;
    uint16_t fillingMaxMinutes_ = 60;
    bool fillingTimedOut_ = false;

    // Active oxygen phase-2 configuration and persisted protocol cursor.
    float o2PoolVolumeM3_ = 50.0f;
    float o2DoseMlPer10M3Week_ = 500.0f;
    uint8_t o2MainHour_ = 20;
    uint8_t o2SplitCount_ = 2;
    bool o2TempComp_ = true;
    float o2LoadFactor_ = 1.0f;
    uint8_t o2MinFilterRunMin_ = 10;
    uint8_t o2ProtocolState_ = O2ProtocolIdle;
    uint16_t o2LastDoseDay_ = 0;
    float o2WeeklyDoneMl_ = 0.0f;
    float o2PendingMl_ = 0.0f;
    uint8_t o2BlockReason_ = O2BlockNone;
    float o2LastPlannedDoseMl_ = 0.0f;
    float o2LastFlowLh_ = 0.0f;
    uint32_t o2LastProgressMs_ = 0;
    uint32_t o2LastPersistMs_ = 0;

    // Controlled pool devices
    uint8_t filtrationDeviceSlot_ = PoolIds::DeviceFiltrationPump;
    uint8_t swgDeviceSlot_ = PoolIds::DeviceChlorineGenerator;
    uint8_t robotDeviceSlot_ = PoolIds::DeviceRobot;
    uint8_t fillingDeviceSlot_ = PoolIds::DeviceFillPump;
    uint8_t phPumpDeviceSlot_ = PoolIds::DevicePhPump;
    uint8_t orpPumpDeviceSlot_ = PoolIds::DeviceChlorinePump;
    uint8_t heaterDeviceSlot_ = PoolIds::DeviceWaterHeater;

    // Runtime flags
    DeviceFsm filtrationFsm_{};
    DeviceFsm swgFsm_{};
    DeviceFsm robotFsm_{};
    DeviceFsm fillingFsm_{};
    DeviceFsm phPumpFsm_{};
    DeviceFsm orpPumpFsm_{};
    DeviceFsm heaterFsm_{};
    uint32_t heatAssistTimingPacked_ = 0;
    uint8_t heatAssistFlags_ = 0;
    HeatAssistReason heatAssistReason_ = HeatAssistReason::Disabled;
    float heatAssistValidatedWaterTempC_ = 0.0f;
    float heatAssistAirTempC_ = 0.0f;
    float heatAssistDeltaC_ = 0.0f;
    uint16_t heatAssistIntervalMin_ = 30U;
    bool heatAssistValidatedWaterTempValid_ = false;
    bool heatAssistAdaptiveInputsValid_ = false;
    TemporalPidState phPidState_{};
    TemporalPidState orpPidState_{};

    bool filtrationWindowActive_ = false;
    bool pendingDailyRecalc_ = false;
    bool pendingDayReset_ = false;
    bool pendingFiltrationReconcile_ = false;
    bool bootControlReady_ = false;
    bool startupActivityPending_ = false;
    uint32_t startupActivitySinceMs_ = 0;

    bool psiError_ = false;
    bool phTankLowError_ = false;
    bool chlorineTankLowError_ = false;
    bool cleaningDone_ = false;
    bool phPidEnabled_ = false;
    bool orpPidEnabled_ = false;

    portMUX_TYPE pendingMux_ = portMUX_INITIALIZER_UNLOCKED;

    ConfigVariable<uint8_t,0> operatingModeVar_{NVS_KEY(NvsKeys::PoolLogic::OperatingMode), "operating_mode", "poollogic/modes", ConfigType::UInt8,
        &operatingMode_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> phCorrectionTypeVar_{NVS_KEY(NvsKeys::PoolLogic::PhCorrectionType), "correction_type", "poollogic/ph", ConfigType::UInt8,
        &phCorrectionType_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> heaterAutoModeVar_{NVS_KEY(NvsKeys::PoolLogic::HeaterAutoMode), "heater_auto_mode", "poollogic/heater", ConfigType::Bool,
        &heaterAutoMode_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> disinfectionTypeVar_{NVS_KEY(NvsKeys::PoolLogic::DisinfectionType), "disinfection_type", "poollogic/modes", ConfigType::UInt8,
                                                   &disinfectionType_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> swgControlModeVar_{NVS_KEY(NvsKeys::PoolLogic::SwgControlMode), "swg_control_mode", "poollogic/swg", ConfigType::UInt8,
                                                 &swgControlMode_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> indoorPoolVar_{NVS_KEY(NvsKeys::PoolLogic::IndoorPool), "indoor", "poollogic/pool", ConfigType::Bool,
                                          &indoorPool_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> automaticCoverVar_{NVS_KEY(NvsKeys::PoolLogic::AutomaticCover), "automatic_cover", "poollogic/pool", ConfigType::Bool,
                                              &automaticCoverPresent_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> coverClosedAtNightVar_{NVS_KEY(NvsKeys::PoolLogic::CoverClosedAtNight), "cover_closed_at_night", "poollogic/pool", ConfigType::Bool,
                                                  &coverClosedAtNight_, ConfigPersistence::Persistent, 0};

    ConfigVariable<float,0> tempLowVar_{NVS_KEY(NvsKeys::PoolLogic::TempLow), "wat_temp_lo_th", "poollogic/filtration", ConfigType::Float,
                                        &waterTempLowThreshold_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> tempSetpointVar_{NVS_KEY(NvsKeys::PoolLogic::TempSetpoint), "wat_temp_setpt", "poollogic/filtration", ConfigType::Float,
                                             &waterTempSetpoint_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> startMinVar_{NVS_KEY(NvsKeys::PoolLogic::FiltrationStartMin), "filtr_start_min", "poollogic/filtration", ConfigType::UInt8,
                                           &filtrationStartMin_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> stopMaxVar_{NVS_KEY(NvsKeys::PoolLogic::FiltrationStopMax), "filtr_stop_max", "poollogic/filtration", ConfigType::UInt8,
                                          &filtrationStopMax_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> calcStartVar_{NVS_KEY(NvsKeys::PoolLogic::FiltrationCalcStart), "filtr_start_clc", "poollogic/filtration", ConfigType::UInt8,
                                            &filtrationCalcStart_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> calcStopVar_{NVS_KEY(NvsKeys::PoolLogic::FiltrationCalcStop), "filtr_stop_clc", "poollogic/filtration", ConfigType::UInt8,
                                           &filtrationCalcStop_, ConfigPersistence::Persistent, 0};

    ConfigVariable<IoId,0> phIdVar_{NVS_KEY(NvsKeys::PoolLogic::PhIoId), "ph_io_id", "poollogic/sensors", ConfigType::UInt16,
                                       &phIoId_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> phCirculationOnlyVar_{NVS_KEY(NvsKeys::PoolLogic::PhCirculationOnly),
        "ph_only_circulating", "poollogic/sensors", ConfigType::Bool,
        &phCirculationOnly_, ConfigPersistence::Persistent, 0};
    ConfigVariable<IoId,0> orpIdVar_{NVS_KEY(NvsKeys::PoolLogic::OrpIoId), "dis_io_id", "poollogic/sensors", ConfigType::UInt16,
                                        &orpIoId_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> orpCirculationOnlyVar_{NVS_KEY(NvsKeys::PoolLogic::OrpCirculationOnly),
        "dis_only_circulating", "poollogic/sensors", ConfigType::Bool,
        &orpCirculationOnly_, ConfigPersistence::Persistent, 0};
    ConfigVariable<IoId,0> psiIdVar_{NVS_KEY(NvsKeys::PoolLogic::PsiIoId), "psi_io_id", "poollogic/sensors", ConfigType::UInt16,
                                        &psiIoId_, ConfigPersistence::Persistent, 0};
    ConfigVariable<IoId,0> waterTempIdVar_{NVS_KEY(NvsKeys::PoolLogic::WaterTempIoId), "wat_temp_io_id", "poollogic/sensors", ConfigType::UInt16,
                                              &waterTempIoId_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> waterTempCirculationOnlyVar_{NVS_KEY(NvsKeys::PoolLogic::WaterTempCirculationOnly),
        "wat_temp_only_circulating", "poollogic/sensors", ConfigType::Bool,
        &waterTempCirculationOnly_, ConfigPersistence::Persistent, 0};
    ConfigVariable<IoId,0> airTempIdVar_{NVS_KEY(NvsKeys::PoolLogic::AirTempIoId), "air_temp_io_id", "poollogic/sensors", ConfigType::UInt16,
                                            &airTempIoId_, ConfigPersistence::Persistent, 0};
    ConfigVariable<IoId,0> levelIdVar_{NVS_KEY(NvsKeys::PoolLogic::LevelIoId), "pool_lvl_io_id", "poollogic/sensors", ConfigType::UInt16,
                                          &levelIoId_, ConfigPersistence::Persistent, 0};
    ConfigVariable<IoId,0> phLevelIdVar_{NVS_KEY(NvsKeys::PoolLogic::PhLevelIoId), "ph_lvl_io_id", "poollogic/sensors", ConfigType::UInt16,
                                            &phLevelIoId_, ConfigPersistence::Persistent, 0};
    ConfigVariable<IoId,0> chlorineLevelIdVar_{NVS_KEY(NvsKeys::PoolLogic::ChlorineLevelIoId), "chl_lvl_io_id", "poollogic/sensors", ConfigType::UInt16,
                                                  &chlorineLevelIoId_, ConfigPersistence::Persistent, 0};

    ConfigVariable<float,0> psiLowVar_{NVS_KEY(NvsKeys::PoolLogic::PsiLow), "psi_low_th", "poollogic/safety", ConfigType::Float,
                                       &psiLowThreshold_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> psiHighVar_{NVS_KEY(NvsKeys::PoolLogic::PsiHigh), "psi_high_th", "poollogic/safety", ConfigType::Float,
                                        &psiHighThreshold_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> winterStartVar_{NVS_KEY(NvsKeys::PoolLogic::WinterStart), "winter_start_t", "poollogic/safety", ConfigType::Float,
                                            &winterStartTempC_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> freezeHoldVar_{NVS_KEY(NvsKeys::PoolLogic::FreezeHold), "freeze_hold_t", "poollogic/safety", ConfigType::Float,
                                           &freezeHoldTempC_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> secureElectroVar_{NVS_KEY(NvsKeys::PoolLogic::SecureElectro), "secure_elec_t", "poollogic/swg", ConfigType::Float,
                                              &secureElectroTempC_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> phSetpointVar_{NVS_KEY(NvsKeys::PoolLogic::PhSetpoint), "ph_setpoint", "poollogic/ph", ConfigType::Float,
                                           &phSetpoint_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> orpSetpointVar_{NVS_KEY(NvsKeys::PoolLogic::OrpSetpoint), "dis_setpoint", "poollogic/chlorine", ConfigType::Float,
                                            &orpSetpoint_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> heaterSetpointVar_{NVS_KEY(NvsKeys::PoolLogic::HeaterSetpoint), "heater_setpoint", "poollogic/heater", ConfigType::Float,
                                               &heaterSetpoint_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> phKpVar_{NVS_KEY(NvsKeys::PoolLogic::PhKp), "ph_kp", "poollogic/ph", ConfigType::Float,
                                     &phKp_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> phKiVar_{NVS_KEY(NvsKeys::PoolLogic::PhKi), "ph_ki", "poollogic/ph", ConfigType::Float,
                                     &phKi_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> phKdVar_{NVS_KEY(NvsKeys::PoolLogic::PhKd), "ph_kd", "poollogic/ph", ConfigType::Float,
                                     &phKd_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> orpKpVar_{NVS_KEY(NvsKeys::PoolLogic::OrpKp), "dis_kp", "poollogic/chlorine", ConfigType::Float,
                                      &orpKp_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> orpKiVar_{NVS_KEY(NvsKeys::PoolLogic::OrpKi), "dis_ki", "poollogic/chlorine", ConfigType::Float,
                                      &orpKi_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> orpKdVar_{NVS_KEY(NvsKeys::PoolLogic::OrpKd), "dis_kd", "poollogic/chlorine", ConfigType::Float,
                                      &orpKd_, ConfigPersistence::Persistent, 0};
    ConfigVariable<int32_t,0> phWindowMsVar_{NVS_KEY(NvsKeys::PoolLogic::PhWindowMs), "ph_window_ms", "poollogic/ph", ConfigType::Int32,
                                             &phWindowMs_, ConfigPersistence::Persistent, 0};
    ConfigVariable<int32_t,0> orpWindowMsVar_{NVS_KEY(NvsKeys::PoolLogic::OrpWindowMs), "dis_window_ms", "poollogic/chlorine", ConfigType::Int32,
                                              &orpWindowMs_, ConfigPersistence::Persistent, 0};
    ConfigVariable<int32_t,0> pidMinOnMsVar_{NVS_KEY(NvsKeys::PoolLogic::PidMinOnMs), "pid_min_on_ms", "poollogic/regulation", ConfigType::Int32,
                                             &pidMinOnMs_, ConfigPersistence::Persistent, 0};
    ConfigVariable<int32_t,0> pidSampleMsVar_{NVS_KEY(NvsKeys::PoolLogic::PidSampleMs), "pid_sample_ms", "poollogic/regulation", ConfigType::Int32,
                                              &pidSampleMs_, ConfigPersistence::Persistent, 0};

    ConfigVariable<uint8_t,0> psiDelayVar_{NVS_KEY(NvsKeys::PoolLogic::PsiDelay), "psi_start_dly_s", "poollogic/safety", ConfigType::UInt8,
                                           &psiStartupDelaySec_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> delayPidsVar_{NVS_KEY(NvsKeys::PoolLogic::DelayPids), "dly_pid_min", "poollogic/regulation", ConfigType::UInt8,
                                            &delayPidsMin_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> delayElectroVar_{NVS_KEY(NvsKeys::PoolLogic::DelayElectro), "dly_electro_min", "poollogic/swg", ConfigType::UInt8,
                                               &delayElectroMin_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> robotMondayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotMonday), "robot_day_1", "poollogic/robot", ConfigType::Bool,
        &robotWeekdays_[0], ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> robotTuesdayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotTuesday), "robot_day_2", "poollogic/robot", ConfigType::Bool,
        &robotWeekdays_[1], ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> robotWednesdayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotWednesday), "robot_day_3", "poollogic/robot", ConfigType::Bool,
        &robotWeekdays_[2], ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> robotThursdayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotThursday), "robot_day_4", "poollogic/robot", ConfigType::Bool,
        &robotWeekdays_[3], ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> robotFridayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotFriday), "robot_day_5", "poollogic/robot", ConfigType::Bool,
        &robotWeekdays_[4], ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> robotSaturdayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotSaturday), "robot_day_6", "poollogic/robot", ConfigType::Bool,
        &robotWeekdays_[5], ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> robotSundayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotSunday), "robot_day_7", "poollogic/robot", ConfigType::Bool,
        &robotWeekdays_[6], ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> robotDelayVar_{NVS_KEY(NvsKeys::PoolLogic::RobotDelay), "robot_delay_min", "poollogic/robot", ConfigType::UInt8,
                                             &robotDelayMin_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> robotDurationVar_{NVS_KEY(NvsKeys::PoolLogic::RobotDuration), "robot_dur_min", "poollogic/robot", ConfigType::UInt8,
                                                &robotDurationMin_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> fillingMinOnVar_{NVS_KEY(NvsKeys::PoolLogic::FillingMinOn), "fill_min_on_s", "poollogic/refill", ConfigType::UInt8,
                                               &fillingMinOnSec_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint16_t,0> fillingMaxVar_{NVS_KEY(NvsKeys::PoolLogic::FillingMaxMinutes), "fill_max_min", "poollogic/refill", ConfigType::UInt16,
                                             &fillingMaxMinutes_, ConfigPersistence::Persistent, 0};

    ConfigVariable<float,0> o2PoolVolumeVar_{NVS_KEY(NvsKeys::PoolLogic::O2PoolVolumeM3), "pool_volume_m3", "poollogic/o2", ConfigType::Float,
                                             &o2PoolVolumeM3_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> o2DoseVar_{NVS_KEY(NvsKeys::PoolLogic::O2DoseMlPer10M3Week), "dose_ml_10m3_week", "poollogic/o2", ConfigType::Float,
                                       &o2DoseMlPer10M3Week_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> o2MainHourVar_{NVS_KEY(NvsKeys::PoolLogic::O2MainHour), "main_hour", "poollogic/o2", ConfigType::UInt8,
                                             &o2MainHour_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> o2SplitCountVar_{NVS_KEY(NvsKeys::PoolLogic::O2SplitCount), "split_count", "poollogic/o2", ConfigType::UInt8,
                                               &o2SplitCount_, ConfigPersistence::Persistent, 0};
    ConfigVariable<bool,0> o2TempCompVar_{NVS_KEY(NvsKeys::PoolLogic::O2TempComp), "temp_comp", "poollogic/o2", ConfigType::Bool,
                                          &o2TempComp_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> o2LoadFactorVar_{NVS_KEY(NvsKeys::PoolLogic::O2LoadFactor), "load_factor", "poollogic/o2", ConfigType::Float,
                                             &o2LoadFactor_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> o2MinFilterRunVar_{NVS_KEY(NvsKeys::PoolLogic::O2MinFilterRunMin), "min_filter_run_min", "poollogic/o2", ConfigType::UInt8,
                                                 &o2MinFilterRunMin_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> o2ProtocolStateVar_{NVS_KEY(NvsKeys::PoolLogic::O2ProtocolState), "protocol_state", "poollogic/o2", ConfigType::UInt8,
                                                  &o2ProtocolState_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint16_t,0> o2LastDoseDayVar_{NVS_KEY(NvsKeys::PoolLogic::O2LastDoseDay), "last_dose_day", "poollogic/o2", ConfigType::UInt16,
                                                 &o2LastDoseDay_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> o2WeeklyDoneVar_{NVS_KEY(NvsKeys::PoolLogic::O2WeeklyDoneMl), "weekly_done_ml", "poollogic/o2", ConfigType::Float,
                                             &o2WeeklyDoneMl_, ConfigPersistence::Persistent, 0};
    ConfigVariable<float,0> o2PendingVar_{NVS_KEY(NvsKeys::PoolLogic::O2PendingMl), "pending_ml", "poollogic/o2", ConfigType::Float,
                                          &o2PendingMl_, ConfigPersistence::Persistent, 0};

    ConfigVariable<uint8_t,0> filtrationDeviceVar_{NVS_KEY(NvsKeys::PoolLogic::FiltrationSlot), "filtr_slot", "poollogic/devices", ConfigType::UInt8,
                                                   &filtrationDeviceSlot_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> swgDeviceVar_{NVS_KEY(NvsKeys::PoolLogic::SwgSlot), "swg_slot", "poollogic/devices", ConfigType::UInt8,
                                            &swgDeviceSlot_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> robotDeviceVar_{NVS_KEY(NvsKeys::PoolLogic::RobotSlot), "robot_slot", "poollogic/devices", ConfigType::UInt8,
                                              &robotDeviceSlot_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> fillingDeviceVar_{NVS_KEY(NvsKeys::PoolLogic::FillingSlot), "fill_slot", "poollogic/devices", ConfigType::UInt8,
                                                &fillingDeviceSlot_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> phPumpDeviceVar_{NVS_KEY(NvsKeys::PoolLogic::PhPumpSlot), "ph_pump_slot", "poollogic/devices", ConfigType::UInt8,
                                               &phPumpDeviceSlot_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> orpPumpDeviceVar_{NVS_KEY(NvsKeys::PoolLogic::OrpPumpSlot), "dis_pump_slot", "poollogic/devices", ConfigType::UInt8,
                                                &orpPumpDeviceSlot_, ConfigPersistence::Persistent, 0};
    ConfigVariable<uint8_t,0> heaterDeviceVar_{NVS_KEY(NvsKeys::PoolLogic::HeaterSlot), "heater_slot", "poollogic/devices", ConfigType::UInt8,
                                               &heaterDeviceSlot_, ConfigPersistence::Persistent, 0};

    // Serializes temporary override commands with the control loop (never a spinlock).
    struct OverrideLock {
        SemaphoreHandle_t mutex;
        explicit OverrideLock(SemaphoreHandle_t value) : mutex(value) { xSemaphoreTakeRecursive(mutex, portMAX_DELAY); }
        ~OverrideLock() { xSemaphoreGiveRecursive(mutex); }
        OverrideLock(const OverrideLock&) = delete;
        OverrideLock& operator=(const OverrideLock&) = delete;
    };
    StaticSemaphore_t overrideMutexStorage_{};
    SemaphoreHandle_t overrideMutex_ = nullptr;
    bool robotWasForced_ = false;
    bool guidedDeviceOn_(uint8_t slot, bool observed) const;
    bool buildOverrideSnapshot_(uint8_t index, char* out, size_t len, uint32_t& maxTsOut) const;
    void resetOverridePolicies_();
    using OverrideCommand = ActuatorOverrideCommand;
    bool handleOverride_(const CommandRequest& req, char* reply, size_t replyLen, OverrideCommand command);
    static bool cmdOverride_(void*, const CommandRequest&, char*, size_t);
    static bool cmdOverrideOn_(void*, const CommandRequest&, char*, size_t);
    static bool cmdOverrideOff_(void*, const CommandRequest&, char*, size_t);
    static bool cmdRelease_(void*, const CommandRequest&, char*, size_t);
    static bool cmdOverrideDuration_(void*, const CommandRequest&, char*, size_t);


    // Services and adapters
    ConfigStore* cfgStore_ = nullptr;
    EventBus* eventBus_ = nullptr;
    const TimeService* timeSvc_ = nullptr;
    const TimeSchedulerService* schedSvc_ = nullptr;
    const IOServiceV2* ioSvc_ = nullptr;
    const PoolDeviceService* poolSvc_ = nullptr;
    const CommandService* commandSvc_ = nullptr;
    const MqttService* mqttSvc_ = nullptr;
    const AlarmService* alarmSvc_ = nullptr;
    const ActivityLogService* activityLogSvc_ = nullptr;
    static bool serviceGetPoolCharacteristics_(void* ctx, PoolCharacteristics* outCharacteristics);
    bool getPoolCharacteristics_(PoolCharacteristics& outCharacteristics) const;
    static bool serviceGetPoolOperatingConfiguration_(
        void* ctx,
        PoolOperatingConfiguration* outConfiguration);
    bool getPoolOperatingConfiguration_(PoolOperatingConfiguration& outConfiguration) const;
    static bool serviceGetDeviceAssignments_(void* ctx, PoolDeviceAssignments* outAssignments);
    static bool serviceGetDeviceSetpoint_(void* ctx, uint8_t slot, float* out);
    static bool serviceSetDeviceSetpoint_(void* ctx, uint8_t slot, float value);
    bool deviceAssignmentsReady_ = false;
    PoolConfigurationService poolConfigurationSvc_{
        &PoolLogicModule::serviceGetPoolCharacteristics_,
        &PoolLogicModule::serviceGetPoolOperatingConfiguration_,
        this,
        &PoolLogicModule::serviceGetDeviceAssignments_,
        &PoolLogicModule::serviceGetDeviceSetpoint_,
        &PoolLogicModule::serviceSetDeviceSetpoint_,
        &PoolLogicModule::serviceManualControlAllowed_,
        &PoolLogicModule::serviceSensorPublicationPolicy_
    };
    MqttConfigRouteProducer* cfgMqttPub_ = nullptr;

    // Lifecycle
    static void onEventStatic_(const Event& e, void* user);
    void onEvent_(const Event& e);
    void normalizeDeviceSlots_();
    void logDeviceSlotConfig_() const;
    void logDeviceSlotBinding_(const char* role, uint8_t slot, int8_t expectedType) const;
    bool activityTimeReady_() const;
    void emitStartupActivityIfReady_(uint32_t nowMs);

    // Scheduler
    void ensureDailySlot_();
    bool applyFiltrationWindowSlot_(uint8_t startHour, uint8_t stopHour);
    bool currentFiltrationWindowActive_(uint8_t startHour, uint8_t stopHour, bool& activeOut) const;
    bool computeFiltrationWindow_(float waterTemp, uint8_t& startHourOut, uint8_t& stopHourOut, uint8_t& durationOut);
    bool recalcAndApplyFiltrationWindow_(uint8_t* startHourOut = nullptr,
                                         uint8_t* stopHourOut = nullptr,
                                         uint8_t* durationOut = nullptr);

    // Control
    bool psiLowMonitoringActive_(uint32_t nowMs) const;
    static AlarmCondState condPsiLowStatic_(void* ctx, uint32_t nowMs);
    static AlarmCondState condPsiHighStatic_(void* ctx, uint32_t nowMs);
    static AlarmCondState condPhTankLowStatic_(void* ctx, uint32_t nowMs);
    static AlarmCondState condChlorineTankLowStatic_(void* ctx, uint32_t nowMs);
    static AlarmCondState condWaterLevelLowStatic_(void* ctx, uint32_t nowMs);
    static AlarmCondState condPhPumpMaxUptimeStatic_(void* ctx, uint32_t nowMs);
    static AlarmCondState condChlorinePumpMaxUptimeStatic_(void* ctx, uint32_t nowMs);
    AlarmCondState condPumpMaxUptime_(uint8_t deviceSlot) const;
    bool readDeviceActualOn_(uint8_t deviceSlot, bool& onOut) const;
    struct DeviceControlInfo {
        bool available = false;
        bool sharedRs485 = false;
        bool serialStartupPending = false;
        bool guidedOn = false;
        bool forced = false;
        bool enabled = false;
        PoolSetpointUnit unit{};
        float guidedSetpoint = 0;
        uint8_t blockReason = 0;
        IoId ioId = IO_ID_INVALID;
    };
    DeviceControlInfo readDeviceControlInfo_(uint8_t deviceSlot) const;
    bool writeDeviceDesired_(uint8_t deviceSlot, bool on);
    bool setPoolDeviceWritesEnabled_(bool enabled);
    void syncDeviceState_(uint8_t deviceSlot, DeviceFsm& fsm, uint32_t nowMs, bool& turnedOnOut, bool& turnedOffOut);
    void syncAllDeviceStates_(uint32_t nowMs);
    void syncModeStateTraces_(uint32_t nowMs);
    void adoptBootDeviceState_(uint32_t nowMs);
    uint32_t stateUptimeSec_(const DeviceFsm& fsm, uint32_t nowMs) const;
    bool loadAnalogSensor_(IoId ioId, float& out, uint32_t* tsMsOut = nullptr) const;
    bool loadDigitalSensor_(IoId ioId, bool& out) const;
    void resetTemporalPidState_(TemporalPidState& st, uint32_t nowMs);
    bool stepTemporalPid_(TemporalPidState& st,
                          float input,
                          float setpoint,
                          float kp,
                          float ki,
                          float kd,
                          int32_t windowMsCfg,
                          bool positiveWhenInputHigh,
                          uint32_t nowMs,
                          bool& demandOnOut,
                          uint32_t& outputOnMsOut);
    void applyDeviceControl_(uint8_t deviceSlot, const char* label, DeviceFsm& fsm, bool desired, uint32_t nowMs);
    void runControlLoop_(uint32_t nowMs);
    ActivityRole activityRoleForDeviceSlot_(uint8_t deviceSlot) const;
    const char* activityRoleLabel_(ActivityRole role) const;
    void emitActivity_(ActivityCode code,
                       ActivitySource source,
                       ActivitySeverity severity,
                       ActivityRole role,
                       ActivityState state,
                       ActivityReason reason,
                       uint8_t deviceSlot,
                       const char* title,
                       const char* detail,
                       const char* icon,
                       const Actor& actor) const;
    void emitDeviceActivity_(bool requested,
                             bool on,
                             uint8_t deviceSlot,
                             const char* label,
                             ActivityReason reason) const;

    bool isDisinfectionType_(DisinfectionType type) const;
    bool readPoolDeviceFlowLh_(uint8_t deviceSlot, float& flowLhOut) const;
    bool currentPoolLocalTime_(uint16_t& dayKeyOut,
                             uint16_t& weekKeyOut,
                             uint8_t& weekDayMon0Out,
                             uint8_t& hourOut) const;
    bool isO2DoseDay_(uint8_t weekDayMon0) const;
    float o2TemperatureFactor_(bool haveWaterTemp, float waterTemp) const;
    float computeO2WeeklyDoseMl_(bool haveWaterTemp, float waterTemp) const;
    void setO2ProtocolState_(uint8_t state, uint8_t blockReason, uint32_t nowMs);
    void persistO2Protocol_(uint32_t nowMs, bool force);
    bool stepO2Protocol_(bool filtrationOn,
                         uint32_t filtrationRunMin,
                         bool haveWaterTemp,
                         float waterTemp,
                         bool psiError,
                         bool tankLow,
                         uint32_t nowMs,
                         bool& requestFiltrationOut,
                         bool& pumpDesiredOut);
    static const char* disinfectionTypeStr_(uint8_t type);
    static const char* swgControlModeStr_(uint8_t mode);
    static const char* o2ProtocolStateStr_(uint8_t state);
    static const char* o2BlockReasonStr_(uint8_t reason);

    // Runtime
    MqttBuildResult buildCfgBase_(MqttBuildContext& buildCtx);

    // Commands
    static bool cmdFiltrationWriteStatic_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdFiltrationRecalcStatic_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdOperatingModeSetStatic_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdMqttControlStatic_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdDeviceWriteStatic_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    bool cmdDeviceWrite_(const CommandRequest& req, char* reply, size_t replyLen);
    bool cmdFiltrationWrite_(const CommandRequest& req, char* reply, size_t replyLen);
    bool cmdFiltrationRecalc_(const CommandRequest& req, char* reply, size_t replyLen);
    bool cmdOperatingModeSet_(const CommandRequest& req, char* reply, size_t replyLen);
    bool cmdMqttControl_(const CommandRequest& req, char* reply, size_t replyLen);
};
