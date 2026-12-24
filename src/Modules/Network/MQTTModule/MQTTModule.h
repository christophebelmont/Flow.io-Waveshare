#pragma once
/**
 * @file MQTTModule.h
 * @brief Unified MQTT module with job-based TX core.
 *
 * Public facade only. The implementation is split across Lifecycle / Transport /
 * Queue / Rx / Producers translation units.
 */

#include "Core/Module.h"
#include "Core/DataStore/PendingDataKeys.h"
#include "Core/NvsKeys.h"
#include "Core/ConfigTypes.h"
#include "Core/ErrorCodes.h"
#include "Core/RuntimeUi.h"
#include "Core/ServiceBinding.h"
#include "Core/SystemLimits.h"
#include "Core/ConfigDefaults.h"
#include "Core/Services/ISystemHealth.h"
#include "Core/RuntimeSnapshotProvider.h"
#include "Modules/Network/MQTTModule/MqttConfigRouteProducer.h"
#include "Core/Services/Services.h"
#include "Modules/Network/MQTTModule/RuntimeProducer.h"
#include <mqtt_client.h>
#include "MqttDiagnostics.h"

struct HmiService;

/** @brief MQTT configuration values. */
struct MQTTConfig {
    bool enabled = false;
    char host[Limits::Mqtt::Buffers::Host] = FLOW_WIRDEF_MQ_HOST;
    int32_t port = FLOW_WIRDEF_MQ_PORT;
    char user[Limits::Mqtt::Buffers::User] = FLOW_WIRDEF_MQ_USER;
    char pass[Limits::Mqtt::Buffers::Pass] = FLOW_WIRDEF_MQ_PASS;
    char baseTopic[Limits::Mqtt::Buffers::BaseTopic] = FLOW_WIRDEF_MQ_BASE;
    char topicDeviceId[Limits::Mqtt::Buffers::DeviceId] = FLOW_WIRDEF_MQ_TID;
    char deviceName[Limits::Mqtt::Buffers::DeviceName] = "";
};

/** @brief MQTT connection state. */
enum class MQTTState : uint8_t { Disabled, WaitingNetwork, Connecting, Connected, ErrorWait };

class MQTTModule : public Module, public IRuntimeUiValueProvider {
public:
    static constexpr ModuleId contractId() { return ModuleId::Mqtt; }
    ModuleId moduleId() const override { return contractId(); }
    ModuleId runtimeUiProviderModuleId() const override { return moduleId(); }
    const char* taskName() const override { return "mqtt"; }
    BaseType_t taskCore() const override { return 0; }
    uint8_t taskCount() const override { return 1; }
    TaskStackSource externalTaskStackSource() override;

    static constexpr uint8_t contractDependencyCount(bool = false) { return 5; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        if (i == 1) return ModuleId::Wifi;
        if (i == 2) return ModuleId::Command;
        if (i == 3) return ModuleId::Time;
        if (i == 4) return ModuleId::Alarm;
        return ModuleId::Unknown;
    }

    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void onConfigLoaded(ConfigStore& cfg, ServiceRegistry& services) override;
    bool canStart(ConfigStore&, ServiceRegistry& services) override {
        if (!cfgData_.enabled) return true;
        const NetworkAccessService* net = services.get<NetworkAccessService>(ServiceId::NetworkAccess);
        return net && net->mode && net->mode(net->ctx) == NetworkAccessMode::Station;
    }
    void onStart(ConfigStore& cfg, ServiceRegistry& services) override;
    void loop() override;
    uint16_t taskMinStackFreeBytes() const override { return 1536; }
    uint16_t taskStackSize() const override { return Limits::Mqtt::TaskStackSize; }
    UBaseType_t taskStackCaps() const override {
        // RX configuration patches and commands synchronously persist to NVS.
        // Flash writes can disable the cache, so this stack must stay in internal RAM.
        return MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    }
    uint32_t startDelayMs() const override {
        return 4000U;
    }

    bool addRuntimePublisher(const char* topic,
                             uint32_t periodMs,
                             int qos,
                             bool retain,
                             bool (*build)(MQTTModule* self, char* out, size_t outLen),
                             bool allowNoPayload = false,
                             bool topicIsSuffix = false);

    bool registerRuntimeProvider(const IRuntimeSnapshotProvider* provider);
    bool enqueue(uint8_t producerId, uint16_t messageId, MqttPublishPriority priority, uint8_t flags = 0);
    MqttAdmissionResult tryEnqueueBackground(uint8_t producerId, uint16_t messageId, MqttPublishPriority priority);
    bool registerProducer(const MqttPublishProducer* producer);
    bool registerInboundHandler(const MqttInboundHandler* handler);
    bool writeRuntimeUiValue(uint8_t valueId, IRuntimeUiWriter& writer) const override;

    void formatTopic(char* out, size_t outLen, const char* suffix) const;
    bool isConnected() const { return state_ == MQTTState::Connected; }
    DataStore* dataStorePtr() const { return dataStore_; }

private:
    enum RuntimeUiValueId : uint8_t {
        RuntimeUiReady = 1,
        RuntimeUiServer = 2,
        RuntimeUiRxDrop = 3,
        RuntimeUiParseFail = 4,
        RuntimeUiHandlerFail = 5,
        RuntimeUiOversizeDrop = 6,
    };

    struct RxMsg {
        bool retained = false;
        uint32_t receivedMs = 0;
        char topic[Limits::Mqtt::Buffers::RxTopic];
        char payload[Limits::Mqtt::Buffers::RxPayload];
    };

    struct RuntimePublisher {
        bool used = false;
        uint16_t messageId = 0;
        const char* topic = nullptr;
        bool topicIsSuffix = false;
        uint32_t periodMs = 0;
        uint32_t nextDueMs = 0;
        uint8_t qos = 0;
        bool retain = false;
        bool (*build)(MQTTModule* self, char* out, size_t outLen) = nullptr;
        bool allowNoPayload = false;
    };

    struct AckMessage {
        bool used = false;
        uint16_t messageId = 0;
        uint8_t qos = 0;
        bool retain = false;
        char topicSuffix[16] = {0};
        char payload[Limits::Mqtt::Buffers::Reply] = {0};
    };

    enum class JobState : uint8_t { Free, Queued, Processing, WaitingForQueue };

    struct JobStateCounts {
        uint16_t queued = 0;
        uint16_t processing = 0;
        uint16_t waiting = 0;
    };

    struct QueueCounters {
        uint32_t admitted = 0;
        uint32_t coalesced = 0;
        uint32_t dequeued = 0;
        uint32_t released = 0;
        uint64_t residenceMs = 0;
        uint32_t rejected[MqttDiagnostics::SourceCount][3]{};
        uint32_t backgroundDeferred = 0;
    };

    struct QueueSnapshot {
        uint32_t atMs = 0;
        uint16_t used = 0;
        uint16_t free = 0;
        uint16_t background = 0;
        JobStateCounts states{};
        uint16_t physical[3]{};
        uint16_t live[3]{};
        uint16_t stale[3]{};
        uint32_t oldestMs = 0;
        bool invariant = true;
        QueueCounters counters{};
    };

    struct Job {
        JobState state = JobState::Free;
        MqttAdmissionClass admissionClass = MqttAdmissionClass::Immediate;
        bool requeueAfterProcess = false;
        uint8_t producerId = 0;
        uint16_t messageId = 0;
        uint8_t priority = 0;
        uint8_t flags = 0;
        uint8_t retryCount = 0;
        uint32_t notBeforeMs = 0;
        uint32_t admittedMs = 0;
        uint8_t queuedPrio = 0;
        uint16_t queueToken = 0;
    };

    struct JobQueueItem {
        uint8_t slot = 0;
        uint16_t token = 0;
    };

    template <size_t N>
    struct JobRing {
        JobQueueItem items[N]{};
        uint16_t head = 0;
        uint16_t tail = 0;
        uint16_t count = 0;
    };

    struct ScratchBuffers {
        char topic[Limits::Mqtt::Buffers::DynamicTopic] = {0};
        char payload[Limits::Mqtt::Buffers::Publish] = {0};
        char reply[Limits::Mqtt::Buffers::Reply] = {0};
    };

    static constexpr uint8_t ProducerIdAck = 1;
    static constexpr uint8_t ProducerIdStatus = 2;
    static constexpr uint8_t ProducerIdConfig = 41;
    static constexpr uint8_t ProducerIdRuntime = RuntimeProducer::ProducerId;
    static constexpr uint8_t ProducerIdAlarm = 5;

    static constexpr uint16_t StatusMsgOnline = 1;
    // Delete retained values previously published under rt/remotedisplay/*.
    // These are normal queued MQTT messages with bounded retry/backoff.
    static constexpr uint16_t StatusMsgLegacyNextionBase = 8;
    static constexpr uint8_t LegacyNextionTopicCount = 4;
    static constexpr uint32_t LegacyNextionRetryMs = 2000U;
    static constexpr uint16_t StatusMsgRuntimeBase = 32;

    static constexpr uint16_t AlarmMsgMeta = 1;
    static constexpr uint16_t AlarmMsgPack = 2;
    static constexpr uint16_t AlarmMsgStateBase = 100;

    static constexpr uint8_t MaxProducers = Limits::Mqtt::Capacity::MaxProducers;
    static constexpr uint8_t MaxInboundHandlers = Limits::Mqtt::Capacity::MaxInboundHandlers;
    static constexpr uint8_t MaxAckMessages = Limits::Mqtt::Capacity::MaxAckMessages;
    static constexpr uint8_t MaxJobs = Limits::Mqtt::Capacity::MaxJobs;
    static constexpr uint8_t MaxBackgroundJobs = Limits::Mqtt::Capacity::MaxBackgroundJobs;
    static constexpr uint16_t RetryMinMs = 250;
    static constexpr uint16_t RetryMaxMs = 10000;
    static constexpr uint8_t ProcessBudgetPerTick = 1;

    static constexpr uint16_t HighQueueCap = Limits::Mqtt::Capacity::HighQueueCap;
    static constexpr uint16_t NormalQueueCap = Limits::Mqtt::Capacity::NormalQueueCap;
    static constexpr uint16_t LowQueueCap = Limits::Mqtt::Capacity::LowQueueCap;

    MQTTConfig cfgData_{};
    ConfigVariable<char,0> hostVar_{
        NVS_KEY(NvsKeys::Mqtt::Host), "host", "mqtt", ConfigType::CharArray,
        (char*)cfgData_.host, ConfigPersistence::Persistent, sizeof(cfgData_.host)
    };
    ConfigVariable<int32_t,0> portVar_{
        NVS_KEY(NvsKeys::Mqtt::Port), "port", "mqtt", ConfigType::Int32,
        &cfgData_.port, ConfigPersistence::Persistent, 0
    };
    ConfigVariable<char,0> userVar_{
        NVS_KEY(NvsKeys::Mqtt::User), "user", "mqtt", ConfigType::CharArray,
        (char*)cfgData_.user, ConfigPersistence::Persistent, sizeof(cfgData_.user)
    };
    ConfigVariable<char,0> passVar_{
        NVS_KEY(NvsKeys::Mqtt::Pass), "pass", "mqtt", ConfigType::CharArray,
        (char*)cfgData_.pass, ConfigPersistence::Persistent, sizeof(cfgData_.pass)
    };
    ConfigVariable<char,0> baseTopicVar_{
        NVS_KEY(NvsKeys::Mqtt::BaseTopic), "baseTopic", "mqtt", ConfigType::CharArray,
        (char*)cfgData_.baseTopic, ConfigPersistence::Persistent, sizeof(cfgData_.baseTopic)
    };
    ConfigVariable<char,0> topicDeviceIdVar_{
        NVS_KEY(NvsKeys::Mqtt::TopicDeviceId), "topicDeviceId", "mqtt", ConfigType::CharArray,
        (char*)cfgData_.topicDeviceId, ConfigPersistence::Persistent, sizeof(cfgData_.topicDeviceId)
    };
    ConfigVariable<char,0> deviceNameVar_{
        NVS_KEY(NvsKeys::Mqtt::DeviceName), "deviceName", "mqtt", ConfigType::CharArray,
        (char*)cfgData_.deviceName, ConfigPersistence::Persistent, sizeof(cfgData_.deviceName)
    };
    ConfigVariable<bool,0> enabledVar_{
        NVS_KEY(NvsKeys::Mqtt::Enabled), "enabled", "mqtt", ConfigType::Bool,
        &cfgData_.enabled, ConfigPersistence::Persistent, 0
    };

    MQTTState state_ = MQTTState::WaitingNetwork;
    uint32_t stateTs_ = 0;

    esp_mqtt_client_handle_t client_ = nullptr;
    SemaphoreHandle_t clientStackMutex_ = nullptr;
    std::atomic<TaskHandle_t> clientStackTask_{nullptr};
    uint32_t clientStackGeneration_ = 1;
    bool clientStarted_ = false;
    bool clientConfigDirty_ = true;
    bool suppressDisconnectEvent_ = false;

    const WifiService* wifiSvc_ = nullptr;
    const CommandService* cmdSvc_ = nullptr;
    const ConfigStoreService* cfgSvc_ = nullptr;
    const TimeSchedulerService* timeSchedSvc_ = nullptr;
    const AlarmService* alarmSvc_ = nullptr;
    const LogHubService* logHub_ = nullptr;
    EventBus* eventBus_ = nullptr;
    const SystemHealthService* systemHealth_ = nullptr;
    DataStore* dataStore_ = nullptr;

    char deviceId_[Limits::Mqtt::Buffers::DeviceId] = {0};
    char topicCmd_[Limits::Mqtt::Buffers::Topic] = {0};
    char topicStatus_[Limits::Mqtt::Buffers::Topic] = {0};
    char topicCfgSet_[Limits::Mqtt::Buffers::Topic] = {0};
    char brokerUri_[Limits::Mqtt::Buffers::DynamicTopic] = {0};

    QueueHandle_t rxQ_ = nullptr;
    StaticQueue_t rxQueueStruct_{};
    uint8_t* rxQueueStorage_ = nullptr;

    const MqttPublishProducer* producers_[MaxProducers]{};
    uint8_t producerCount_ = 0;
    uint8_t backgroundProducerCursor_ = 0;
    portMUX_TYPE producerMux_ = portMUX_INITIALIZER_UNLOCKED;
    const MqttInboundHandler* inboundHandlers_[MaxInboundHandlers]{};
    uint8_t inboundHandlerCount_ = 0;
    portMUX_TYPE inboundMux_ = portMUX_INITIALIZER_UNLOCKED;

    struct TxStorage {
        Job jobs[MaxJobs]{};
        QueueCounters counters{};
        JobRing<HighQueueCap> highQ{};
        JobRing<NormalQueueCap> normalQ{};
        JobRing<LowQueueCap> lowQ{};
        AckMessage ackMessages[MaxAckMessages]{};
    };

    // Constructed during single-threaded init, before publishing the service.
    // The pointer and storage remain valid for the firmware lifetime; no ISR access.
    TxStorage* txStorage_ = nullptr;
    portMUX_TYPE jobsMux_ = portMUX_INITIALIZER_UNLOCKED;
    uint16_t backgroundJobs_ = 0; // Protected by jobsMux_, including Processing/WaitingForQueue.

    ScratchBuffers* scratch_ = nullptr;

    uint8_t ackWriteCursor_ = 0;
    uint16_t ackNextMessageId_ = 1;

    // The remote peer is read from the paired HMI service. Runtime MQTT
    // values are only published when they change and republished on connect.
    const HmiService* hmiSvc_ = nullptr;
    // All Nextion states live below rt/nextion/. ESP32 firmware stays in
    // rt/nextion/remote/esp32_firmware_version, never in the TFT version.
    char remotePublishedIp_[20]{};
    char nextionPublishedConnected_[8]{};
    char remotePublishedEsp32Firmware_[48]{};
    char hmiPublishedTransport_[8]{};
    char hmiPublishedNextionVersion_[32]{};
    char remotePendingIp_[20]{};
    char nextionPendingConnected_[8]{};
    char remotePendingEsp32Firmware_[48]{};
    char hmiPendingTransport_[8]{};
    char hmiPendingNextionVersion_[32]{};
    // Keep retrying tombstone admission at low cadence if startup MQTT queues
    // are full. Cleared only when the queued publish is accepted.
    std::atomic<uint8_t> legacyNextionCleanupPendingMask_{0U};
    uint32_t lastLegacyNextionCleanupAttemptMs_ = 0U;

    RuntimePublisher runtimePublishers_[Limits::Mqtt::Capacity::MaxPublishers]{};
    uint8_t runtimePublisherCount_ = 0;
    MqttConfigRouteProducer* cfgProducer_ = nullptr;
    RuntimeProducer runtimeProducerCore_{};

    bool netReady_ = false;
    uint32_t netReadyTs_ = 0;
    uint8_t retryCount_ = 0;
    uint32_t retryDelayMs_ = Limits::Mqtt::Backoff::MinMs;

    uint32_t rxDropCount_ = 0;
    uint32_t parseFailCount_ = 0;
    uint32_t handlerFailCount_ = 0;
    uint32_t oversizeDropCount_ = 0;
    uint32_t lastEnqueueIssueLogMs_ = 0;
    uint8_t queueRetryCursor_[3]{};
    uint32_t lastDataChangedTraceLogMs_ = 0;
    uint32_t lastPublishDispatchMs_ = 0;
    uint32_t lastMemoryGuardLogMs_ = 0;
    // Publishes refused by the internal memory reserve: since the last log line,
    // and over the whole blocked period (reported once publishing resumes).
    uint32_t memoryGuardBlockedSinceMs_ = 0;
    uint32_t memoryGuardRefusedTotal_ = 0;
    uint32_t memoryGuardRefusedSinceLog_ = 0;
    uint32_t memoryGuardSizeMin_ = 0;
    uint32_t memoryGuardSizeMax_ = 0;
    uint32_t mqttClientStackReportDueMs_ = 0;
    bool mqttClientStackReportPending_ = false;
    uint32_t occLastReportMs_ = 0;
    QueueCounters lastReportedCounters_{};
    uint16_t occMaxJobs_ = 0;
    uint16_t occMaxHigh_ = 0;
    uint16_t occMaxNormal_ = 0;
    uint16_t occMaxLow_ = 0;

    MqttPublishProducer ackProducerDesc_{};
    MqttPublishProducer statusProducerDesc_{};
    MqttPublishProducer runtimeProducerDesc_{};
    MqttPublishProducer alarmProducerDesc_{};

    // Lifecycle and public service surface
    bool enqueueSvc_(uint8_t producerId, uint16_t messageId, uint8_t prio, uint8_t flags);
    void formatTopicSvc_(const char* suffix, char* out, size_t outLen) const;
    void setState_(MQTTState s);
    static void onRuntimeInitialSnapshotCompleteStatic_(void* ctx);
    void onRuntimeInitialSnapshotComplete_();
    void reportClientResourcesIfDue_(uint32_t nowMs);
    static TaskStackReadStatus acquireClientTaskStack_(void* ctx, TaskHandle_t& handle, uint32_t& generation);
    static void releaseClientTaskStack_(void* ctx);
    bool allocateTxStorage_();
    bool allocateScratchBuffers_();
    bool allocateRxQueue_();
    void refreshTopicDeviceId_();
    void buildTopics_();
    static void onEventStatic_(const Event& e, void* user);
    void onEvent_(const Event& e);
    void handleEvent_(const Event& e);
    PendingDataKeys pendingDataKeys_;

    // Transport
    void connectMqtt_();
    bool ensureClient_();
    void stopClient_(bool intentional);
    void destroyClient_();
    void onConnect_(bool sessionPresent);
    void onDisconnect_(const esp_mqtt_error_codes_t* err);
    void onMessage_(const char* topic,
                    size_t topicLen,
                    const char* payload,
                    size_t len,
                    size_t index,
                    size_t total, bool retained);
    static void mqttEventHandlerStatic_(void* handler_args,
                                        esp_event_base_t base,
                                        int32_t event_id,
                                        void* event_data);

    // Rx path
    void processRx_(const RxMsg& msg);
    void processRxCmd_(const RxMsg& msg);
    void processRxCfgSet_(const RxMsg& msg);
    void publishRxError_(const char* ackTopicSuffix, ErrorCode code, const char* where, bool parseFailure);
    void syncRxMetrics_();
    void countRxDrop_();
    void countOversizeDrop_();

    // Queue and dispatch
    bool tryPublishNow_(const char* topic, const char* payload, uint8_t qos, bool retain);
    void processJobs_(uint32_t nowMs);
    bool enqueueJob_(uint8_t producerId, uint16_t messageId, uint8_t priority, uint8_t flags);
    MqttAdmissionResult admitJob_(uint8_t producerId, uint16_t messageId, uint8_t priority,
                                 uint8_t flags, MqttAdmissionClass admissionClass);
    void snapshotQueueStatsNoLock_(QueueSnapshot& snapshot, uint32_t nowMs) const;
    void logQueueSnapshot_(const QueueSnapshot& snapshot) const;
    void logEnqueueIssue_(uint8_t producerId, uint16_t messageId, uint8_t priority,
                          const char* reason, const QueueSnapshot& snapshot, bool accepted);
    bool queuePush_(uint8_t prio, const JobQueueItem& item);
    bool queuePop_(uint8_t prio, JobQueueItem& out);
    // Caller holds jobsMux_. A failed promotion preserves the old queue entry.
    bool queueSlot_(uint8_t slotIdx, uint8_t prio);
    void deferJob_(uint8_t slotIdx);
    void releaseJob_(uint8_t slotIdx);
    void retryPendingJobsNoLock_(uint32_t nowMs);
    bool dequeueNextJob_(uint32_t nowMs, uint8_t& slotIdx);
    int16_t findJobSlot_(uint8_t producerId, uint16_t messageId) const;
    int16_t allocJobSlot_();
    const MqttPublishProducer* findProducer_(uint8_t producerId) const;
    void updateAndReportQueueOccupancy_(uint32_t nowMs);

    // Producers and runtime publishing
    void enqueueAlarmFullSync_();
    void tickProducers_(uint32_t nowMs);
    bool enqueueAck_(const char* topicSuffix,
                     const char* payload,
                     uint8_t qos,
                     bool retain,
                     MqttPublishPriority priority);
    static MqttBuildResult buildAckStatic_(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx);
    static void onAckPublishedStatic_(void* ctx, uint16_t messageId);
    static void onAckDroppedStatic_(void* ctx, uint16_t messageId);
    static MqttBuildResult buildStatusStatic_(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx);
    static void onStatusPublishedStatic_(void* ctx, uint16_t messageId);
    void onStatusPublished_(uint16_t messageId);
    static MqttBuildResult buildAlarmStatic_(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx);
    MqttBuildResult buildAck_(uint16_t messageId, MqttBuildContext& buildCtx);
    void onAckPublished_(uint16_t messageId);
    void onAckDropped_(uint16_t messageId);
    enum class NextionField : uint8_t { RemoteIp, Connected, Esp32Firmware, Transport, ActiveNextionVersion };
    bool buildNextionValue_(NextionField field, char* out, size_t outLen);
    static bool buildRemoteNextionIp_(MQTTModule* self, char* out, size_t len);
    static bool buildNextionConnected_(MQTTModule* self, char* out, size_t len);
    static bool buildRemoteEsp32Firmware_(MQTTModule* self, char* out, size_t len);
    static bool buildHmiTransport_(MQTTModule* self, char* out, size_t len);
    static bool buildActiveNextionVersion_(MQTTModule* self, char* out, size_t len);
    MqttBuildResult buildStatus_(uint16_t messageId, MqttBuildContext& buildCtx);
    MqttBuildResult buildAlarm_(uint16_t messageId, MqttBuildContext& buildCtx);

    bool removeInbound_(const MqttInboundHandler* handler);
    std::atomic<bool> refreshExternal_{false};
    uint32_t retryExternalAt_ = 0;
    void subscribeExternal_();
    MqttService mqttSvc_{
        ServiceBinding::bind<&MQTTModule::enqueueSvc_>,
        ServiceBinding::bind<&MQTTModule::registerProducer>,
        ServiceBinding::bind<&MQTTModule::formatTopicSvc_>,
        ServiceBinding::bind<&MQTTModule::isConnected>,
        ServiceBinding::bind<&MQTTModule::registerInboundHandler>,
        this,
        ServiceBinding::bind<&MQTTModule::tryEnqueueBackground>,
        ServiceBinding::bind<&MQTTModule::removeInbound_>
    };
};
