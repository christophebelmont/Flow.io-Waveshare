#pragma once
/**
 * @file AlarmModule.h
 * @brief Central alarm registry/evaluation engine.
 */

#include "Core/Module.h"
#include "Core/RuntimeUi.h"
#include "Core/ServiceBinding.h"
#include "Modules/Network/MQTTModule/MqttConfigRouteProducer.h"
#include "Core/NvsKeys.h"
#include "Core/SystemLimits.h"
#include "Core/Services/Services.h"

struct CommandRequest;

class AlarmModule : public Module, public IRuntimeUiValueProvider {
public:
    static constexpr ModuleId contractId() { return ModuleId::Alarm; }
    ModuleId moduleId() const override { return contractId(); }
    ModuleId runtimeUiProviderModuleId() const override { return moduleId(); }
    const char* taskName() const override { return "alarms"; }
    BaseType_t taskCore() const override { return 1; }
    uint16_t taskStackSize() const override { return 2560; }
    UBaseType_t taskStackCaps() const override {
        return MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    }
    TaskTimingContract taskTiming() const override { return {TaskCadence::Periodic, 20000U}; }
    uint8_t taskCount() const override { return 1; }

    static constexpr uint8_t contractDependencyCount(bool = false) { return 3; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        if (i == 1) return ModuleId::EventBus;
        if (i == 2) return ModuleId::Command;
        return ModuleId::Unknown;
    }

    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void onConfigLoaded(ConfigStore&, ServiceRegistry&) override;
    void loop() override;
    bool writeRuntimeUiValue(uint8_t valueId, IRuntimeUiWriter& writer) const override;

private:
    enum RuntimeUiValueId : uint8_t {
        RuntimeUiActiveMask = 1,
        RuntimeUiResettableMask = 2,
        RuntimeUiConditionMask = 3,
    };

    struct AlarmSlot {
        bool used = false;
        AlarmId id = AlarmId::None;
        AlarmRegistration def{};
        AlarmCondFn condFn = nullptr;
        void* condCtx = nullptr;

        bool active = false;
        AlarmCondState lastCond = AlarmCondState::Unknown;
        uint32_t onSinceMs = 0;
        uint32_t offSinceMs = 0;
        uint32_t activeSinceMs = 0;
        uint64_t lastRaisedUnixSec = 0;
        uint32_t lastChangeMs = 0;
        uint32_t lastNotifyMs = 0;
    };

    static bool cmdList_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdReset_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdResetSlot_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdResetAll_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);

    bool registerAlarmSvc_(const AlarmRegistration* def, AlarmCondFn condFn, void* condCtx);
    bool registerAlarm_(const AlarmRegistration& def, AlarmCondFn condFn, void* condCtx);
    bool reset_(AlarmId id);
    bool resetWithActor_(AlarmId id, const Actor& actor);
    uint8_t resetAll_();
    uint8_t resetAllWithActor_(const Actor& actor);
    bool isActive_(AlarmId id) const;
    bool isResettable_(AlarmId id) const;
    uint8_t activeCount_() const;
    AlarmSeverity highestSeverity_() const;
    bool buildSnapshot_(char* out, size_t len) const;
    uint8_t listIds_(AlarmId* out, uint8_t max) const;
    bool buildAlarmState_(AlarmId id, char* out, size_t len) const;
    bool readState_(AlarmId id, AlarmState* out) const;
    bool buildPacked_(char* out, size_t len, uint8_t slotCount) const;
    bool handleCmdReset_(const CommandRequest& req, char* reply, size_t replyLen);
    bool handleCmdResetSlot_(const CommandRequest& req, char* reply, size_t replyLen);
    bool slotAlarmId_(uint8_t slot, AlarmId& outId) const;
    void evaluateOnce_(uint32_t nowMs);
    uint32_t buildRuntimeMask_(RuntimeUiValueId valueId) const;

    int16_t findSlotById_(AlarmId id) const;
    int16_t findFreeSlot_() const;
    void emitAlarmEvent_(EventId id, AlarmId alarmId) const;
    void emitAlarmActivity_(ActivityCode code, AlarmId alarmId, const Actor& actor);
    void noteAlarmNotified_(AlarmId id, uint32_t nowMs);
    uint8_t takeDueAlarmReminderIds_(AlarmId* out, uint8_t max, uint32_t nowMs);
    static bool delayReached_(uint32_t sinceMs, uint32_t delayMs, uint32_t nowMs);
    static const char* condStateStr_(AlarmCondState s);
    void registerHaEntities_(ServiceRegistry& services);

    AlarmService alarmSvc_{
        ServiceBinding::bind<&AlarmModule::registerAlarmSvc_>,
        ServiceBinding::bind<&AlarmModule::reset_>,
        ServiceBinding::bind<&AlarmModule::resetAll_>,
        ServiceBinding::bind<&AlarmModule::isActive_>,
        ServiceBinding::bind<&AlarmModule::isResettable_>,
        ServiceBinding::bind<&AlarmModule::activeCount_>,
        ServiceBinding::bind_or<&AlarmModule::highestSeverity_, AlarmSeverity::Info>,
        ServiceBinding::bind<&AlarmModule::buildSnapshot_>,
        ServiceBinding::bind<&AlarmModule::listIds_>,
        ServiceBinding::bind<&AlarmModule::buildAlarmState_>,
        ServiceBinding::bind<&AlarmModule::buildPacked_>,
        this,
        ServiceBinding::bind<&AlarmModule::readState_>
    };

    const LogHubService* logHub_ = nullptr;
    EventBus* eventBus_ = nullptr;
    const CommandService* cmdSvc_ = nullptr;
    const HAService* haSvc_ = nullptr;
    const ActivityLogService* activityLogSvc_ = nullptr;
    const TimeService* timeSvc_ = nullptr;
    bool haEntitiesRegistered_ = false;
    // HA entries borrow these strings for retained discovery publication.
    // Allocate only occupied slots in PSRAM; they live with the alarm registry.
    struct HaAlarmDiscovery {
        char stateObject[24];
        char resetObject[24];
        char stateTopic[32];
        char resetName[64];
        char resetPayload[64];
    };
    HaAlarmDiscovery* haAlarms_[Limits::Alarm::MaxAlarms]{};

    bool enabled_ = true;
    int32_t evalPeriodMsCfg_ = (int32_t)Limits::Alarm::DefaultEvalPeriodMs;

    ConfigVariable<bool,0> enabledVar_{
        NVS_KEY(NvsKeys::Alarm::Enabled), "enabled", "alarms", ConfigType::Bool,
        &enabled_, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<int32_t,0> evalPeriodVar_{
        NVS_KEY(NvsKeys::Alarm::EvalPeriodMs), "eval_period_ms", "alarms", ConfigType::Int32,
        &evalPeriodMsCfg_, ConfigPersistence::Persistent, 0
    };

    mutable portMUX_TYPE slotsMux_ = portMUX_INITIALIZER_UNLOCKED;
    AlarmSlot slots_[Limits::Alarm::MaxAlarms]{};
    MqttConfigRouteProducer* cfgMqttPub_ = nullptr;
};
