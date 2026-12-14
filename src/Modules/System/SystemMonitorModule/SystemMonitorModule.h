#pragma once
/**
 * @file SystemMonitorModule.h
 * @brief Periodic system health/metrics reporting module.
 */
#include "Core/Module.h"
#include "Core/PerformanceDiagnostics.h"
#include "Core/DurationSamples.h"
#include "Core/EventBus/EventBus.h"
#include "Modules/Network/MQTTModule/MqttConfigRouteProducer.h"
#include "Core/NvsKeys.h"
#include "Core/ServiceBinding.h"
#include "Core/Services/Services.h"
#include "Core/Services/ISystemHealth.h"
#include "Core/SystemStats.h"

// forward decl to avoid include dependency
class ModuleManager;

/**
 * @brief Active module that logs system metrics and health.
 */
class SystemMonitorModule : public Module {
public:
    /** @brief Module id. */
    static constexpr ModuleId contractId() { return ModuleId::SystemMonitor; }
    ModuleId moduleId() const override { return contractId(); }
    /** @brief Task name. */
    const char* taskName() const override { return "sysmon"; }
    /** @brief Pin monitoring module on core 0. */
    BaseType_t taskCore() const override { return 0; }
    uint16_t taskStackSize() const override { return 5120; }
    UBaseType_t taskStackCaps() const override {
        return MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    }
    uint8_t taskCount() const override { return 1; }

    /** @brief Depends on log hub and EventBus for diagnostics. */
    static constexpr uint8_t contractDependencyCount(bool = false) { return 2; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        if (i == 1) return ModuleId::EventBus;
        return ModuleId::Unknown;
    }

    /** @brief Initialize monitoring. */
    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void onConfigLoaded(ConfigStore&, ServiceRegistry& services) override;
    /** @brief Monitoring loop. */
    void loop() override;

    // Needed to report task stack stats of all modules
    /** @brief Set ModuleManager for task stack reporting. */
    void setModuleManager(ModuleManager* mm) { moduleManager = mm; }

private:
    // Capacity of the optional, on-demand SDK snapshot.
    static constexpr size_t kTaskStatusSnapshotCapacity =
        Limits::Core::Capacity::MaxModuleTasks + 32U;
    static constexpr size_t kTaskHealthReportBatch = 3;
    static constexpr uint32_t kMinHealthReportIntervalMs = 1000;
    static constexpr uint32_t kStackSamplePeriodMs = 100;
    struct StackSlot {
        TaskStackSource source{};
        TaskStackSample sample{};
        uint16_t id = 0;
    };
    static constexpr uint32_t kHeapWatchSamplePeriodMs = 50U;
    static constexpr uint32_t kHeapWatchTripFreeBytes = 2048U;
    static constexpr uint32_t kHeapWatchRecoverFreeBytes = 8192U;
    static constexpr uint32_t kHeapWatchDumpDelayMs = 1500U;
    static constexpr size_t kHeapWatchSampleCount = 160U;
    static constexpr size_t kHeapWatchDumpSampleCount = 24U;
    static constexpr size_t kHeapWatchTaskNameLen = 12U;
#ifdef CONFIG_HEAP_TASK_TRACKING
    static constexpr size_t kHeapWatchTaskTotalsMax = 12U;
#endif

    struct TaskAlert {
        uint32_t lateStarts = 0;
        uint32_t workOverruns = 0;
        bool lowStack = false;
        bool overdue = false;
    };

    struct HeapWatchSample {
        uint32_t uptimeMs = 0;
        uint32_t freeBytes = 0;
        uint32_t minFreeBytes = 0;
        uint32_t largestFreeBlock = 0;
        uint32_t internalFreeBytes = 0;
        uint32_t internalMinFreeBytes = 0;
        uint32_t internalLargestFreeBlock = 0;
    };

#ifdef CONFIG_HEAP_TASK_TRACKING
    struct HeapWatchTaskTotal {
        uint32_t sizeBytes = 0;
        uint32_t blockCount = 0;
        char taskName[kHeapWatchTaskNameLen] = {0};
    };
#endif

    struct SystemMonitorConfig {
        int32_t tracePeriodMs = 5000;
        bool webWatchdogEnabled = true;
        int32_t webWatchdogCheckPeriodMs = 2000;
        int32_t webWatchdogStaleMs = 5000;
        int32_t webWatchdogBootGraceMs = 60000;
        int32_t webWatchdogMaxFailures = 3;
        bool webWatchdogAutoReboot = true;
    };

    ModuleManager* moduleManager = nullptr;
    ConfigStore* cfgStore_ = nullptr;
    ServiceRegistry* services_ = nullptr;

    const WifiService* wifiSvc = nullptr;
    const NetworkAccessService* netAccessSvc_ = nullptr;
    const WebInterfaceService* webInterfaceSvc_ = nullptr;
    const FirmwareUpdateService* fwUpdateSvc_ = nullptr;
    const CommandService* cmdSvc_ = nullptr;
    const ConfigStoreService* cfgSvc = nullptr;
    const LogHubService* logHub = nullptr;
    const HAService* haSvc_ = nullptr;
    EventBus* eventBus_ = nullptr;
    StackSlot* stackSlots_ = nullptr;
    uint8_t externalStackCount_ = 0;
    uint8_t nextStackSample_ = 0;
    uint32_t lastStackSampleMs_ = 0;
    portMUX_TYPE stackSamplesMux_ = portMUX_INITIALIZER_UNLOCKED;
    std::atomic<bool> captureRequested_{false};
    // 0: normal 5s+ summary; 1: detailed 2s summary. CPU snapshots are
    // never collected from the time-critical IO task.
    std::atomic<uint8_t> diagnosticsMode_{0};
    std::atomic<uint32_t> lastTaskCaptureRequestMs_{0};
#if FLOW_PERFORMANCE_DIAGNOSTICS
    DurationSamples taskCaptureDurations_{};
    TaskWakeInterval lastTaskCapture_{};
#endif
    portMUX_TYPE healthSnapshotMux_ = portMUX_INITIALIZER_UNLOCKED;
    SystemHealthSnapshot healthSnapshot_{};
    SystemHealthSnapshot readHealthSnapshot_();
    TaskStackSample readTaskStack_(uint16_t taskId);
    void readCore1Runtime_(TaskRuntimeSnapshot& out);
    SystemHealthService healthService_{ServiceBinding::bind<&SystemMonitorModule::readHealthSnapshot_>, this,
                                      ServiceBinding::bind<&SystemMonitorModule::readTaskStack_>,
#if FLOW_PERFORMANCE_DIAGNOSTICS
                                      {ServiceBinding::bind<&SystemMonitorModule::readCore1Runtime_>, this}
#endif
                                      };
    TaskAlert taskAlerts_[Limits::Core::Capacity::MaxTaskHealthEntries]{};
    size_t nextTaskHealthReport_ = 0;
    bool haEntitiesRegistered_ = false;

    uint32_t lastJsonDumpMs = 0;
    uint32_t lastHeapWatchSampleMs_ = 0;
    uint32_t heapWatchLastSeenMinFree_ = UINT32_MAX;
    uint32_t heapWatchTriggerMs_ = 0;
    uint32_t heapWatchTriggerFreeBytes_ = 0;
    uint32_t heapWatchTriggerMinFreeBytes_ = 0;
    uint32_t heapWatchTriggerLargestFreeBlock_ = 0;
    uint32_t traceCycleStartMs_ = 0;
    uint32_t lastHealthReportMs_ = 0;
    uint32_t lastWebWatchdogCheckMs_ = 0;
    uint32_t memoryPressureStateSinceMs_ = 0;
    size_t heapWatchWriteIndex_ = 0;
    size_t heapWatchCount_ = 0;
    size_t heapWatchFrozenWriteIndex_ = 0;
    size_t heapWatchFrozenCount_ = 0;
    uint8_t webWatchdogConsecutiveFailures_ = 0;
    bool bootInfoLogged_ = false;
    bool heapWatchTripActive_ = false;
    bool heapWatchDumpPending_ = false;
    bool webWatchdogRebootIssued_ = false;
    bool memoryPressureRebootIssued_ = false;
    bool healthReportedThisCycle_ = false;
    bool heapLoggedThisCycle_ = false;
    bool buffersLoggedThisCycle_ = false;
    MqttConfigRouteProducer* cfgMqttPub_ = nullptr;
    HeapWatchSample* heapWatchSamples_ = nullptr;
    char heapWatchTriggerReason_[20] = {0};
    uint8_t memoryPressureState_ = 0; // 0=normal,1=constrained,2=shedding,3=critical,4=panic
#ifdef CONFIG_HEAP_TASK_TRACKING
    HeapWatchTaskTotal heapWatchTaskTotals_[kHeapWatchTaskTotalsMax]{};
    size_t heapWatchTaskTotalCount_ = 0;
#endif

    void logBootInfo();
    void logHeapStats();
    void logTaskHealth(SystemHealthSnapshot::Tasks& summary);
    void sampleTaskStack_(uint32_t nowMs);
    void captureTasksIfRequested_();
    void pollMemoryMetrics_(uint32_t nowMs);
    static bool requestTaskCapture_(void* ctx, const CommandRequest&, char* reply, size_t replyLen);
    static bool setDiagnosticsMode_(void* ctx, const CommandRequest&, char* reply, size_t replyLen);
    void logEventBusHealth(const EventBus::QueueSnapshot& queue);
    void sampleSystemHealth_();
    void logTrackedBuffers();
    void pollHeapWatch_(uint32_t now);
    void appendHeapWatchSample_(const SystemStatsSnapshot& snap);
    void armHeapWatchDump_(const SystemStatsSnapshot& snap, const char* reason);
    void dumpHeapWatch_();
    void dumpHeapWatchWindow_() const;
    void logPendingHeapAllocFailure_();
    void pollMemoryPressureReboot_(uint32_t now);
    void pollWebWatchdog_(uint32_t now);
#ifdef CONFIG_HEAP_TASK_TRACKING
    void captureHeapWatchTaskTotals_();
    void dumpHeapWatchTaskTotals_() const;
#endif
    void buildHealthJson(char* out, size_t outLen);
    void registerHaEntities_(ServiceRegistry& services);

    static const char* wifiStateStr(WifiState st);

    SystemMonitorConfig cfgData_{};
    ConfigVariable<int32_t,0> tracePeriodVar_{
        NVS_KEY(NvsKeys::SystemMonitor::TracePeriodMs), "trace_period_ms", "sysmon", ConfigType::Int32,
        &cfgData_.tracePeriodMs, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<bool,0> webWatchdogEnabledVar_{
        NVS_KEY(NvsKeys::SystemMonitor::WebWatchdogEnabled), "web_watchdog_enabled", "sysmon", ConfigType::Bool,
        &cfgData_.webWatchdogEnabled, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<int32_t,0> webWatchdogCheckPeriodVar_{
        NVS_KEY(NvsKeys::SystemMonitor::WebWatchdogCheckPeriodMs), "web_watchdog_check_period_ms", "sysmon", ConfigType::Int32,
        &cfgData_.webWatchdogCheckPeriodMs, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<int32_t,0> webWatchdogStaleVar_{
        NVS_KEY(NvsKeys::SystemMonitor::WebWatchdogStaleMs), "web_watchdog_stale_ms", "sysmon", ConfigType::Int32,
        &cfgData_.webWatchdogStaleMs, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<int32_t,0> webWatchdogBootGraceVar_{
        NVS_KEY(NvsKeys::SystemMonitor::WebWatchdogBootGraceMs), "web_watchdog_boot_grace_ms", "sysmon", ConfigType::Int32,
        &cfgData_.webWatchdogBootGraceMs, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<int32_t,0> webWatchdogMaxFailuresVar_{
        NVS_KEY(NvsKeys::SystemMonitor::WebWatchdogMaxFailures), "web_watchdog_max_failures", "sysmon", ConfigType::Int32,
        &cfgData_.webWatchdogMaxFailures, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<bool,0> webWatchdogAutoRebootVar_{
        NVS_KEY(NvsKeys::SystemMonitor::WebWatchdogAutoReboot), "web_watchdog_auto_reboot", "sysmon", ConfigType::Bool,
        &cfgData_.webWatchdogAutoReboot, ConfigPersistence::Persistent, 0
    };
};
