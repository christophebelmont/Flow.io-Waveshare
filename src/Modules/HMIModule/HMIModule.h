#pragma once
#include "../../../shared/hmi/NextionHomeRecovery.h"
/**
 * @file HMIModule.h
 * @brief UI orchestration module (menu model + HMI driver).
 */

#include "App/BuildFlags.h"
#include "Core/I2cBus.h"
#include "Core/Module.h"
#include "Core/DataStore/PendingDataKeys.h"
#include "Core/NvsKeys.h"
#include "Core/ServiceBinding.h"
#include "Core/EventBus/EventBus.h"
#include "Core/Services/Services.h"
#include "Domain/Pool/PoolIds.h"
#include "Modules/HMIModule/HmiCalibrationSession.h"
#include "Modules/HMIModule/ConfigMenuModel.h"
#include "Modules/HMIModule/HmiBootTransport.h"
#include "Modules/HMIModule/Drivers/HmiDriverTypes.h"
#include "Modules/HMIModule/Drivers/NextionDriver.h"
#include "Modules/HMIModule/Drivers/Pcf8574LedPanelDriver.h"
#include "Modules/HMIModule/Drivers/RemoteHmiUdpDriver.h"
#include "Modules/HMIModule/Drivers/TfaVeniceRf433Sink.h"
#include "Modules/HMIModule/Drivers/Ws2812StatusLedDriver.h"
#include "Modules/Network/HmiUdpServerModule/HmiUdpServerModule.h"

struct BoardSpec;
struct PoolOperatingConfiguration;

class HMIModule : public Module {
public:
    HMIModule() = default;
    explicit HMIModule(const BoardSpec& board);

    static constexpr ModuleId contractId() { return ModuleId::Hmi; }
    ModuleId moduleId() const override { return contractId(); }
    const char* taskName() const override { return "HMI"; }
    BaseType_t taskCore() const override { return 1; }
    uint16_t taskStackSize() const override { return 6144; }
    uint8_t taskCount() const override { return 1; }
    uint32_t startDelayMs() const override {
        return 0U;
    }

    static constexpr uint8_t contractDependencyCount(bool = false) { return 10; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        if (i == 1) return ModuleId::ConfigStore;
        if (i == 2) return ModuleId::EventBus;
        if (i == 3) return ModuleId::DataStore;
        if (i == 4) return ModuleId::Io;
        if (i == 5) return ModuleId::Alarm;
        if (i == 6) return ModuleId::Command;
        if (i == 7) return ModuleId::Time;
        if (i == 8) return ModuleId::Wifi;
        if (i == 9) return ModuleId::HmiUdpServer;
        return ModuleId::Unknown;
    }

    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void onConfigLoaded(ConfigStore& cfg, ServiceRegistry& services) override;
    void loop() override;
    void setRemoteUdpServer(HmiUdpServerModule* server);

private:
    struct ConfigData {
        bool ledsEnabled = true;
        bool waveshareLedEnabled =
            true;
        char nextionTransport[8] = "local";
        char nextionHomeSkin[8] = "origin";
        uint16_t nextionSleepTimeout = 60U;
        IoId nextionMotionIoId =
            ioIdFromSlot(digitalInputSlot(PoolInputSlots::Pir));
        bool veniceEnabled = false;
        int32_t veniceTxGpio = -1;
    } cfgData_{};

    ConfigVariable<bool,0> ledsEnabledVar_{
        NVS_KEY(NvsKeys::Hmi::LedsEnabled), "enabled", "hmi/leds",
        ConfigType::Bool, &cfgData_.ledsEnabled, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<bool,0> waveshareLedEnabledVar_{
        NVS_KEY(NvsKeys::Hmi::WaveshareLedEnabled), "waveshare_enabled", "hmi/leds",
        ConfigType::Bool, &cfgData_.waveshareLedEnabled, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<char,0> transportVar_{
        NVS_KEY(NvsKeys::Hmi::NextionTransport), "transport", "hmi/nextion",
        ConfigType::CharArray, cfgData_.nextionTransport,
        ConfigPersistence::Persistent, sizeof(cfgData_.nextionTransport)
    };
    ConfigVariable<char,0> nextionHomeSkinVar_{
        NVS_KEY(NvsKeys::Hmi::NextionHomeSkin), "home_skin", "hmi/nextion",
        ConfigType::CharArray, cfgData_.nextionHomeSkin,
        ConfigPersistence::Persistent, sizeof(cfgData_.nextionHomeSkin)
    };
    ConfigVariable<uint16_t,0> nextionSleepTimeoutVar_{
        NVS_KEY(NvsKeys::Hmi::NextionSleepTimeout), "sleep_timeout", "hmi/nextion",
        ConfigType::UInt16, &cfgData_.nextionSleepTimeout, ConfigPersistence::Persistent, 0
    };
    bool nextionSleepPending_ = true;
    bool nextionSkinPending_ = false;
    uint32_t lastNextionSleepAttemptMs_ = 0U;
    ConfigVariable<IoId,0> nextionMotionIoIdVar_{
        NVS_KEY(NvsKeys::Hmi::NextionMotionIoId), "motion_io_id", "hmi/nextion",
        ConfigType::UInt16, &cfgData_.nextionMotionIoId, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<bool,0> veniceEnabledVar_{
        NVS_KEY(NvsKeys::Hmi::VeniceEnabled), "enabled", "hmi/venice",
        ConfigType::Bool, &cfgData_.veniceEnabled, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<int32_t,0> veniceTxGpioVar_{
        NVS_KEY(NvsKeys::Hmi::VeniceTxGpio), "tx_gpio", "hmi/venice",
        ConfigType::Int32, &cfgData_.veniceTxGpio, ConfigPersistence::Persistent, 0
    };
    const LogHubService* logHub_ = nullptr;
    const ConfigStoreService* cfgSvc_ = nullptr;
    const DataStoreService* dsSvc_ = nullptr;
    const AlarmService* alarmSvc_ = nullptr;
    const IOServiceV2* ioSvc_ = nullptr;
    const DomainStatusService* domainStatusSvc_ = nullptr;
    const CommandService* cmdSvc_ = nullptr;
    const TimeService* timeSvc_ = nullptr;
    const WifiService* wifiSvc_ = nullptr;
    const LocaleService* localeSvc_ = nullptr;
    I2CBus* i2cBus_ = nullptr;
    const NetworkAccessService* netAccessSvc_ = nullptr;
    ServiceRegistry* services_ = nullptr;
    EventBus* eventBus_ = nullptr;

    ConfigMenuModel menu_;
    NextionDriver nextion_;
    RemoteHmiUdpDriver remoteUdp_;
    HmiUdpServerModule* remoteUdpServer_ = nullptr;
    TfaVeniceRf433Sink venice_;
    Pcf8574LedPanelDriver frontLedPanel_;
    Ws2812StatusLedDriver ws2812StatusLed_;
    IHmiDriver* driver_ = nullptr;

    bool driverReady_ = false;
    // Selected once during boot. A remote UDP reconnection never changes transport.
    bool bootTransportSelected_ = false;
    HmiBootTransport bootTransport_ = HmiBootTransport::Disabled;
    // Retry the post-reboot or PIR wake restoration until HomeSync arrives.
    NextionHomeRecovery nextionHomeRecovery_;
    bool displayDisabledByVersion_ = false;
    bool homePageVisible_ = false;
    uint8_t observedDisplayPage_ = 0xFFU;
    uint8_t forceSelectedRole_ = 0xFFU, forceSelectedSlot_ = 0xFFU;
    uint32_t forceReplyAtMs_ = 0;
    char forceReply_[32]{};
    HmiCalibrationSession calibration_{};
    uint8_t calibrationNotice_ = 0;      // Applied/failed/no-value until the next action
    uint32_t calibrationAppliedAtMs_ = 0;
    bool calibrationSettling_ = false;   // Ignore samples computed with the old coefficients
    uint8_t calibrationPolls_ = 0;
    char calibrationSent_[8][32]{};
    // Opt-in via Home action 0x12: Origin never receives unknown Anim fields.
    bool animTelemetryEnabled_ = false;
    bool menuSessionActive_ = false;
    bool menuPageVisible_ = false;
    bool alarmPageActive_ = false;
    bool viewDirty_ = true;
    bool configMenuReady_ = false;
    bool configMenuActive_ = false;
    uint32_t lastRenderMs_ = 0;
    uint32_t lastConfigValueRefreshMs_ = 0;
    uint32_t lastHmiLedDebugMs_ = 0;
    uint8_t ledPage_ = 1;
    uint8_t ledMaskLast_ = 0;
    bool ledMaskValid_ = false;
    bool ws2812AutoWifiMode_ = true;
    bool ws2812AutoWifiApplied_ = false;
    bool ws2812AutoWifiConnectedLast_ = false;
    bool ws2812AutoWifiMqttLast_ = false;
    bool ws2812AutoWifiApModeLast_ = false;
    bool ws2812AutoWifiNormalLast_ = false;
    bool ws2812AutoWifiAlarmActiveLast_ = false;
    bool ws2812AutoWifiAlarmRedPhaseLast_ = false;
    int8_t frontLedI2cSda_ = -1;
    int8_t frontLedI2cScl_ = -1;
    uint32_t frontLedI2cFrequencyHz_ = 100000U;
    uint32_t homePublishMask_ = 0U;
    portMUX_TYPE homePublishMux_ = portMUX_INITIALIZER_UNLOCKED;
    portMUX_TYPE localDisplayUpdateMux_ = portMUX_INITIALIZER_UNLOCKED;
    bool localDisplayUpdateRequested_ = false;
    bool localDisplayUpdateActive_ = false;
    bool firmwareUpdateScreenRequested_ = false;  // Under localDisplayUpdateMux_.
    bool firmwareUpdateScreenDrawn_ = false;      // HMI task only.
    uint32_t firmwareUpdateScreenDrawAttemptMs_ = 0U;
    uint32_t firmwareUpdateScreenWakeMs_ = 0U;
    IoId phIoId_ = ioIdFromSlot(analogInputSlot(1));
    IoId orpIoId_ = ioIdFromSlot(analogInputSlot(0));
    IoId psiIoId_ = ioIdFromSlot(analogInputSlot(2));
    IoId airTempIoId_ = ioIdFromSlot(analogInputSlot(5));
    IoId poolLevelIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::PoolLevel));
    IoId phLevelIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::PhLevel));
    IoId chlorineLevelIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::ChlorineLevel));
    IoId waterTempIoId_ = ioIdFromSlot(analogInputSlot(4));
    IoId waterCounterIoId_ = ioIdFromSlot(digitalInputSlot(PoolInputSlots::WaterMeter));
    uint8_t filtrationDeviceSlot_ = PoolIds::DeviceFiltrationPump;
    uint8_t phPumpDeviceSlot_ = PoolIds::DevicePhPump;
    uint8_t orpPumpDeviceSlot_ = PoolIds::DeviceChlorinePump;
    uint8_t swgDeviceSlot_ = PoolIds::DeviceChlorineGenerator;
    uint8_t robotDeviceSlot_ = PoolIds::DeviceRobot;
    uint8_t lightsDeviceSlot_ = PoolIds::DeviceLights;
    uint8_t heaterDeviceSlot_ = PoolIds::DeviceWaterHeater;
    uint8_t fillingDeviceSlot_ = PoolIds::DeviceFillPump;
    uint8_t phRuntimeIndex_ = 0xFFU;
    uint8_t orpRuntimeIndex_ = 0xFFU;
    uint8_t psiRuntimeIndex_ = 0xFFU;
    uint8_t waterTempRuntimeIndex_ = 0xFFU;
    uint8_t airTempRuntimeIndex_ = 0xFFU;
    uint8_t poolLevelRuntimeIndex_ = 0xFFU;
    uint8_t phLevelRuntimeIndex_ = 0xFFU;
    uint8_t chlorineLevelRuntimeIndex_ = 0xFFU;
    uint8_t waterCounterRuntimeIndex_ = 0xFFU;
    bool wifiNetworkExpected_ = true;
    bool ethernetNetworkExpected_ = false;
    uint32_t lastLedApplyTryMs_ = 0;
    uint32_t lastLedPageToggleMs_ = 0;
    uint32_t lastClockCheckMs_ = 0;
    uint32_t lastHomePeriodicRefreshMs_ = 0;
    uint32_t lastNextionPageProbeMs_ = 0;
    uint32_t lastNextionMotionWakeAttemptMs_ = 0;
    uint32_t lastDisplayVersionProbeMs_ = 0;
    uint32_t lastClockMinuteStamp_ = 0xFFFFFFFFUL;
    uint32_t lastClockDayStamp_ = 0xFFFFFFFFUL;
    uint32_t lastRtcFallbackAttemptMs_ = 0;
    uint32_t lastRtcPushAttemptMs_ = 0;
    uint32_t lastRtcPushDayStamp_ = 0xFFFFFFFFUL;
    bool rtcFallbackCompleted_ = false;
    bool rtcPushPending_ = false;
    bool nextionVersionDetected_ = false;
    bool nextionMotionInputReady_ = false;
    bool nextionMotionActiveLast_ = false;
    bool nextionMotionReadErrorLogged_ = false;
    char nextionVersion_[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    bool homeBindingsRefreshPending_ = false;
    char homeErrorMessage_[96]{};
    uint32_t interlockNoticeAtMs_ = 0;
    bool interlockNoticeActive_ = false;
    uint32_t activeConfigContextToken_ = 0U;
    uint32_t nextConfigContextToken_ = 1U;
    uint8_t alarmPageIndex_ = 0U;
    uint8_t alarmPageCount_ = 1U;
    uint8_t alarmRowCount_ = 0U;
    AlarmId alarmRowIds_[ConfigMenuModel::RowsPerPage]{};
    bool alarmRowResettable_[ConfigMenuModel::RowsPerPage]{};
    char localeLang_[8] = "fr";
    uint32_t localeGenerationSeen_ = 0U;

    static void onEventStatic_(const Event& e, void* user);
    void onEvent_(const Event& e);
    void handleEvent_(const Event& e);
    PendingDataKeys pendingDataKeys_;
    void handleDriverEvent_(const HmiEvent& e);
    void activateHomePage_();
    bool requestRefresh_();
    bool openConfigHome_();
    bool openConfigModule_(const char* module);
    bool setLedPage_(uint8_t page);
    uint8_t getLedPage_() const;
    bool setStatusLedState_(const HmiStatusLedState* state);
    bool getStatusLedState_(HmiStatusLedState* out) const;
    bool setStatusLedAutoWifiMode_(bool enabled);
    bool isStatusLedAutoWifiMode_() const;
    bool setLedCondition_(HmiLedCondition condition, bool active);
    void clearLedConditions_();
    void setBootComplete_();
    bool setLedEnabled_(bool enabled);
    bool setLedBrightness_(uint8_t brightness);
    bool ensureFrontLedPanelReady_();
    void applyFrontLedPanelConfig_();
    bool getDisplayVersion_(char* out, size_t outLen) const;
    bool getLocalDisplayIdentity_(HmiDisplayIdentity* out) const;
    bool setLocalDisplayUpdateMode_(bool enabled, uint16_t timeoutMs);
    bool setFirmwareUpdateScreen_(bool active);
    void synchronizeLocalDisplayUpdateMode_();
    bool readRtcSvc_(HmiRtcDateTime* out, uint16_t timeoutMs);
    bool writeRtcSvc_(const HmiRtcDateTime* value);
    bool refreshCurrentModule_();
    bool render_();
    bool renderAlarmPage_();
    bool refreshConfigMenuValues_();
    bool refreshAlarmPageValues_();
    bool buildMenuJson_(char* out, size_t outLen);
    bool ensureConfigMenuReady_();
    uint32_t cacheCurrentConfigContext_();
    bool restoreConfigContext_(uint32_t token);
    void refreshHomeBindings_();
    bool resolveIoRuntimeIndex_(IoId ioId, uint8_t& outIndex) const;
    uint8_t resolveForceDevice_(uint8_t role) const;
    void publishForceStatus_(uint8_t role);
    bool executeForceRequest_(uint8_t packed);
    struct CalibrationTarget {
        IoId ioId = IO_ID_INVALID;
        int32_t precision = 0;
        char module[16]{};
        char c0Key[16]{};
        char c1Key[16]{};
        HmiCalibrationSession::Coefficients active{};
    };
    bool resolveCalibrationTarget_(uint8_t sensor, CalibrationTarget& out) const;
    bool readCalibrationSample_(const CalibrationTarget& target, float& value) const;
    void publishCalibrationText_(HmiHomeTextField field, const char* text, bool force);
    void publishCalibration_(uint8_t sensor, bool force);
    void executeCalibrationRequest_(uint8_t packed, const char* text);
    bool applyCalibration_(const CalibrationTarget& target, HmiCalibrationSession::Coefficients value);
    bool resolveTreatmentDevice_(uint8_t& slot, bool& electrolysis) const;
    bool readPoolOperatingConfiguration_(PoolOperatingConfiguration& config) const;
    bool readPidSetpoints_(float& phSetpoint, float& orpSetpoint) const;
    bool readPoolDeviceActualOn_(uint8_t slot, bool& on) const;
    bool isAlarmActive_(AlarmId id) const;
    bool isWaterLevelLow_() const;
    uint32_t buildHomeStateBits_() const;
    uint32_t buildHomeAlarmBits_() const;
    bool publishHomeText_(HmiHomeTextField field);
    bool publishHomeGaugePercent_(HmiHomeGaugeField field);
    bool publishHomeStateBits_();
    bool publishHomeAlarmBits_();
    bool validateDriverDisplayVersion_(bool requireDetection);
    void serviceRtcBridge_(uint32_t nowMs);
    bool readNextionRtcAndSetTime_();
    bool pushEspTimeToNextionRtc_();
    void resetClockPublishStamps_();
    void queueClockPublishIfDue_(uint32_t nowMs);
    void queueHomePublish_(uint32_t mask);
    bool functionsPageVisible_() const;
    void flushHomePublish_();
    bool executeHmiCommand_(HmiCommandId command, uint8_t value);
    bool executeCommandBool_(const char* cmdName, bool value);
    bool executePoolDeviceWrite_(uint8_t slot, bool value);
    bool executePoolOperatingMode_(PoolOperatingMode mode);
    void setHomeErrorMessage_(const char* message, bool forceStateRefresh);
    void reportCommandError_(const char* operation, const char* reply);
    void refreshLocale_();
    void markAlarmViewDirty_();
    uint8_t collectAlarmIds_(AlarmId* out, uint8_t max) const;
    bool readAlarmState_(AlarmId id, bool& active, bool& resettable, AlarmCondState& condition) const;
    const char* alarmLabelForId_(AlarmId id) const;
    const char* alarmLabelShortForId_(AlarmId id) const;
    bool buildAlarmPageView_(ConfigMenuView& out, bool valueOnly);
    bool resetAlarmRow_(uint8_t rowIndex);
    bool nextAlarmPage_();
    bool prevAlarmPage_();
    bool isAlarmPageId_(uint8_t pageId) const;
    bool isDisplaySleeping_() const;
    bool getRemoteDisplayStatus_(bool* enabled, bool* connected, uint8_t* protocolVersion) const;
    bool getRemoteDisplayIp_(char* out, size_t outLen) const;
    bool getRemoteDisplayFirmwareVersion_(char* out, size_t outLen) const;
    uint32_t getRemoteDisplayBootGeneration_() const;
    bool getActiveDisplayIdentity_(HmiDisplayIdentity* out) const;
    bool getDisplayTransport_(char* out, size_t outLen) const;
    bool getDisplayConnected_() const;
    void updateNextionMotionWake_(uint32_t nowMs);
    void refreshNetworkExpectations_();
    void applyWs2812AutoWifiProfile_();
    void updateHmiLedConditions_();
    bool hasDomainSlotError_() const;
    bool firstDomainSlotError_(DomainSlotStatus& outStatus) const;
    void logHmiLedDebug_(uint32_t nowMs);
    static const char* hmiLedDisplayStateName_(HmiLedDisplayState state);
    void applyOutputConfig_();
    void selectBootTransport_();
    void applyLedMask_(bool force = false);

    HmiService hmiSvc_{
        ServiceBinding::bind<&HMIModule::requestRefresh_>,
        ServiceBinding::bind<&HMIModule::openConfigHome_>,
        ServiceBinding::bind<&HMIModule::openConfigModule_>,
        ServiceBinding::bind<&HMIModule::buildMenuJson_>,
        ServiceBinding::bind<&HMIModule::setLedPage_>,
        ServiceBinding::bind_or<&HMIModule::getLedPage_, (uint8_t)1U>,
        ServiceBinding::bind<&HMIModule::setStatusLedState_>,
        ServiceBinding::bind<&HMIModule::getStatusLedState_>,
        ServiceBinding::bind<&HMIModule::setStatusLedAutoWifiMode_>,
        ServiceBinding::bind<&HMIModule::isStatusLedAutoWifiMode_>,
        ServiceBinding::bind<&HMIModule::setLedCondition_>,
        ServiceBinding::bind<&HMIModule::clearLedConditions_>,
        ServiceBinding::bind<&HMIModule::setBootComplete_>,
        ServiceBinding::bind<&HMIModule::setLedEnabled_>,
        ServiceBinding::bind<&HMIModule::setLedBrightness_>,
        ServiceBinding::bind<&HMIModule::getDisplayVersion_>,
        ServiceBinding::bind<&HMIModule::getLocalDisplayIdentity_>,
        ServiceBinding::bind<&HMIModule::setLocalDisplayUpdateMode_>,
        ServiceBinding::bind<&HMIModule::readRtcSvc_>,
        ServiceBinding::bind<&HMIModule::writeRtcSvc_>,
        ServiceBinding::bind<&HMIModule::isDisplaySleeping_>,
        ServiceBinding::bind<&HMIModule::getRemoteDisplayStatus_>,
        ServiceBinding::bind<&HMIModule::getRemoteDisplayIp_>,
        ServiceBinding::bind<&HMIModule::getActiveDisplayIdentity_>,
        ServiceBinding::bind<&HMIModule::getRemoteDisplayFirmwareVersion_>,
        ServiceBinding::bind<&HMIModule::getDisplayTransport_>,
        ServiceBinding::bind<&HMIModule::getDisplayConnected_>,
        this
    };
};
