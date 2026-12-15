#pragma once
/**
 * @file FirmwareUpdateModule.h
 * @brief Firmware updater.
 */

#include "Core/Module.h"
#include "Core/ServiceBinding.h"
#include "Core/Services/Services.h"
#include "Core/ConfigTypes.h"
#include "Core/CommandRegistry.h"
#include "FirmwareUpdateReceipt.h"
#include "FirmwareUpdateFailure.h"
#include "Core/ReleaseStorage.h"

#include <esp_ota_ops.h>
#include <freertos/semphr.h>
#include <mbedtls/sha256.h>

struct BoardSpec;

class FirmwareUpdateModule : public Module {
public:
    explicit FirmwareUpdateModule(const BoardSpec& board);

    static constexpr ModuleId contractId() { return ModuleId::FirmwareUpdate; }
    ModuleId moduleId() const override { return contractId(); }
    const char* taskName() const override { return "fwupdate"; }
    BaseType_t taskCore() const override { return 0; }
    uint16_t taskStackSize() const override {
        // Log captures showed stack high-water marks of 2..28 bytes
        // during nested manifest parsing. Provide 2 KiB safety margin,
        // retaining an INTERNAL stack (network/Flash safety).
        return 10240;
    }
    uint8_t taskCount() const override { return 1; }
    uint32_t startDelayMs() const override {
        return 6000U;
    }

    static constexpr uint8_t contractDependencyCount(bool = false) { return 4; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        if (i == 1) return ModuleId::Wifi;
        if (i == 2) return ModuleId::Command;
        if (i == 3) return ModuleId::WebInterface;
        return ModuleId::Unknown;
    }

    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void loop() override;

private:
    static constexpr size_t kUrlLen = 192;
    static constexpr size_t kMsgLen = 120;
    static constexpr size_t kMaxNextionRecoveryArtifacts = 8;

    enum class UpdateState : uint8_t {
        Idle = 0,
        Queued,
        Downloading,
        Flashing,
        Rebooting,
        Done,
        Error
    };

    enum class LocalReleaseStage : uint8_t {
        Idle = 0,
        Prepared,
        WritingFilesystem,
        FilesystemVerified,
        WritingFirmware,
        FirmwareVerified,
        ReadyToBoot,
        Error
    };

    struct LocalImageManifest {
        uint32_t size = 0U;
        uint8_t sha256[32]{};
    };

    struct LocalReleaseTransaction {
        bool active = false;
        bool shaActive = false;
        bool rebootPending = false;
        uint32_t id = 0U;
        uint32_t operationId = 0U;
        uint32_t rebootAtMs = 0U;
        uint32_t lastActivityMs = 0U;
        ReleaseSlot targetSlot = ReleaseSlot::B;
        LocalReleaseStage stage = LocalReleaseStage::Idle;
        char version[32]{};
        char failureReason[144]{};
        LocalImageManifest filesystem{};
        LocalImageManifest firmware{};
        const esp_partition_t* writePartition = nullptr;
        esp_ota_handle_t otaHandle = 0;
        size_t received = 0U;
        uint8_t* stagedImage = nullptr; // one local ZIP artifact in PSRAM
        size_t stagedBytes = 0U;
        mbedtls_sha256_context shaContext{};
    };

    struct UpdateJob {
        bool pending = false;
        uint32_t operationId = 0U;
        FirmwareUpdateTarget target = FirmwareUpdateTarget::Waveshare;
        char url[kUrlLen] = {0};
        char nextionCompatibility[HMI_DISPLAY_MODEL_TEXT_MAX] = {0};
        uint32_t expectedSize = 0U;
        uint8_t nextionSha256[32]{};
        bool nextionHasSha256 = false;
    };

    struct UpdateStatus {
        UpdateState state = UpdateState::Idle;
        uint32_t operationId = 0U;
        FirmwareUpdateTarget target = FirmwareUpdateTarget::Waveshare;
        uint8_t progress = 0;
        uint32_t updatedAtMs = 0;
        char msg[kMsgLen] = {0};
        // Remote paired OTA UI: independent phase and phase-local percentage.
        // Does not change progress semantics for ZIP or Nextion updates.
        char otaStage[28] = {0};
        uint8_t otaStageProgress = 0U;
    };

    struct ManifestCheckJob {
        bool pending = false;
        uint32_t requestId = 0;
        char url[kUrlLen] = {0};
    };

    struct NextionArtifactSelection {
        bool valid = false;
        char displayModel[HMI_DISPLAY_MODEL_TEXT_MAX] = {0};
        char compatibility[HMI_DISPLAY_MODEL_TEXT_MAX] = {0};
        char path[128] = {0};
        char version[HMI_DISPLAY_VERSION_TEXT_MAX] = {0};
        char url[kUrlLen] = {0};
        uint32_t size = 0U;
        uint8_t sha256[32]{};
        bool hasSha256 = false;
    };

    struct ConfigData {
        char updateHost[64] = "";
        char updatePath[64] = "/binary";
    } cfgData_{};

    ConfigVariable<char, 2> updateHostVar_{
        NVS_KEY("up_host"), "update_host", "system/fwupdate",
        ConfigType::CharArray, cfgData_.updateHost, ConfigPersistence::Persistent, sizeof(cfgData_.updateHost)
    };
    ConfigVariable<char, 2> updatePathVar_{
        NVS_KEY("up_base_path"), "update_path", "system/fwupdate",
        ConfigType::CharArray, cfgData_.updatePath, ConfigPersistence::Persistent, sizeof(cfgData_.updatePath)
    };
    ServiceRegistry* services_ = nullptr;
    bool prepareLocalReleaseReboot_();
    bool saveCountersBeforeUpdate_(char* errOut, size_t errOutLen);
    ConfigStore* cfgStore_ = nullptr;
    const LogHubService* logHub_ = nullptr;
    const CommandService* cmdSvc_ = nullptr;
    const WifiService* wifiSvc_ = nullptr;
    const NetworkAccessService* netAccessSvc_ = nullptr;
    const WebInterfaceService* webInterfaceSvc_ = nullptr;
    const HmiService* hmiSvc_ = nullptr;

    int8_t flowIoEnablePin_ = -1;
    int8_t nextionRxPin_ = -1;
    int8_t nextionTxPin_ = -1;
    int8_t nextionRebootPin_ = -1;
    uint32_t nextionNormalBaud_ = 115200U;

    portMUX_TYPE lock_ = portMUX_INITIALIZER_UNLOCKED;
    UpdateJob queuedJob_{};
    UpdateStatus status_{};
    ManifestCheckJob manifestCheckJob_{};
    struct ManifestMetadata {
        FirmwareManifestCheckSnapshot check{};
        NextionArtifactSelection selection{};
        NextionArtifactSelection recoveryArtifacts[kMaxNextionRecoveryArtifacts]{};
    };
    // Allocated before service registration; retained for the firmware lifetime.
    // Task-only data: the lock, update job and OTA stack stay in internal RAM.
    ManifestMetadata* manifestMetadata_ = nullptr;
    size_t nextionRecoveryArtifactCount_ = 0U;
    char* manifestPayload_ = nullptr;
    uint32_t nextManifestRequestId_ = 0;
    uint32_t bootId_ = 0U;
    uint32_t nextOperationId_ = 1U;
    FirmwareUpdateReceipt lastReceipt_{};
    bool hasLastReceipt_ = false;
    // Latest OTA failure is independent of the rolling success receipt.
    OtaFailure::Record lastFailure_{};
    bool hasLastFailure_ = false;
    bool updateStartPending_ = false;
    uint8_t manifestCopyReaders_ = 0;
    bool nextionRebootQueued_ = false;
    bool busy_ = false;
    bool hmiOtaActive_ = false;
    bool firmwareUpdateScreenRequested_ = false;
    uint32_t activeTotalBytes_ = 0;
    uint32_t activeSentBytes_ = 0;
    const char* hardwareName_ = nullptr;
    // ZIP requests arrive from AsyncTCP, whose stack is not intended for
    // SPIFFS mounting, flash erase, OTA validation or NVS checkpointing.
    // Only the fwupdate task executes these operations. The submitter waits,
    // keeping request-owned buffers valid until the call has returned.
    enum class LocalCallKind : uint8_t {
        BeginRelease, BeginImage, WriteImage, EndImage, Commit, Abort
    };
    struct LocalCall {
        LocalCallKind kind = LocalCallKind::BeginRelease;
        uint32_t transactionId = 0U;
        uint32_t* transactionIdOut = nullptr;
        FirmwareUpdateTarget target = FirmwareUpdateTarget::Waveshare;
        const char* manifest = nullptr;
        size_t manifestLen = 0U;
        const uint8_t* data = nullptr;
        size_t imageSize = 0U;
        size_t offset = 0U;
        char* error = nullptr;
        size_t errorLen = 0U;
    };
    bool dispatchLocalCall_(const LocalCall& call, char* errOut, size_t errLen);
    bool executeLocalCall_(const LocalCall& call);
    bool handleQueuedLocalCall_();
    StaticSemaphore_t localCallMutexStorage_{};
    StaticSemaphore_t localCallDoneStorage_{};
    SemaphoreHandle_t localCallMutex_ = nullptr;
    SemaphoreHandle_t localCallDone_ = nullptr;
    LocalCall localCall_{};
    TaskHandle_t localCallOwner_ = nullptr;
    bool localCallPending_ = false; // protected by lock_
    bool localCallInFlight_ = false; // protected by lock_
    bool localCallResult_ = false;
    // Protected by lock_: work is picked up on fwupdate after the HTTP
    // callback acknowledges SHA-256 preverification. Never flash on AsyncTCP.
    bool localFlashQueued_ = false;
    bool localFlashStarted_ = false; // block duplicate queueing during handshake
    uint32_t localFlashStartAfterMs_ = 0U; // ACK grace period
    FirmwareLocalImageProgress localImageProgress_{};
    bool localImageProgressSnapshot_(uint32_t transactionId,
                                     FirmwareUpdateTarget target,
                                     FirmwareLocalImageProgress* out);
    void setLocalImageProgress_(uint32_t transactionId,
                                FirmwareUpdateTarget target,
                                FirmwareLocalImagePhase phase,
                                uint8_t percent,
                                uint32_t received,
                                uint32_t total,
                                const char* reason = nullptr);
    bool flashStagedLocalImage_();
    // fwupdate-task-only rate limit for idle ZIP transaction warnings.
    uint32_t localReleaseLastIdleDiagMs_ = 0U;
    // Rate limits for anomalously slow WriteImage callbacks. Ordinary chunks
    // are still summarized every 256 KiB, without one log per TCP segment.
    uint32_t localSlowRpcLastLogMs_ = 0U;    // submitter task, localCallMutex_
    uint32_t localSlowWorkerLastLogMs_ = 0U; // fwupdate worker only

    StaticSemaphore_t localReleaseMutexStorage_{};
    SemaphoreHandle_t localReleaseMutex_ = nullptr;
    // Mirrored under lock_ so legacy and local update admission checks share
    // one synchronization domain without exposing the transaction internals.
    bool localReleaseActive_ = false;
    LocalReleaseTransaction localRelease_{};
    // Only the OTA worker may create a remote paired-release transaction
    // while busy_ is set; the old UI cannot bypass that admission control.
    TaskHandle_t remoteReleaseWorker_ = nullptr;
    uint32_t remoteReleaseOperationId_ = 0U;

    static bool cmdStatus_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdWaveshare_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdNextion_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdNextionReboot_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);
    static bool cmdSpiffs_(void* userCtx, const CommandRequest& req, char* reply, size_t replyLen);

    bool startUpdate_(FirmwareUpdateTarget target,
                      const char* url,
                      uint32_t* operationIdOut,
                      char* errOut,
                      size_t errOutLen);
    bool queueNextionReboot_(char* errOut, size_t errOutLen);
    bool statusJson_(char* out, size_t outLen);
    bool displaySnapshot_(FirmwareUpdateDisplaySnapshot* out);
    bool isBusy_();
    // Must be called while lock_ is held. Shares the one admission barrier
    // between Nextion, paired firmware+SPIFFS OTA and local release upload.
    bool updateAdmissionBusyLocked_(bool allowCurrentRemoteWorker = false) const;
    bool configJson_(char* out, size_t outLen) const;
    bool startManifestCheck_(uint32_t* requestIdOut, char* errOut, size_t errOutLen);
    bool manifestCheckStatus_(uint32_t requestId, FirmwareManifestCheckSnapshot* out);
    bool copyManifestResult_(uint32_t requestId,
                             char* out,
                             size_t outLen,
                             size_t* copiedLenOut);
    bool setConfig_(const char* updateHost,
                    const char* updatePath,
                    char* errOut,
                    size_t errOutLen);
    bool runJob_(const UpdateJob& job);
    bool runManifestCheck_(const ManifestCheckJob& job,
                           NextionArtifactSelection* nextionSelectionOut,
                           size_t* payloadLenOut,
                           char* errOut,
                           size_t errOutLen);
    bool rememberNextionRecoveryArtifact_(const NextionArtifactSelection& artifact,
                                         char* errOut,
                                         size_t errOutLen);
    bool runWaveshareUpdate_(const UpdateJob& job, char* errOut, size_t errOutLen);
    bool runNextionUpdate_(const UpdateJob& job, char* errOut, size_t errOutLen);
    bool runNextionReboot_(char* errOut, size_t errOutLen);
    bool runSpiffsUpdate_(const UpdateJob& job, char* errOut, size_t errOutLen);
    bool beginLocalRelease_(const char* manifestJson,
                            size_t manifestLen,
                            uint32_t* transactionIdOut,
                            char* errOut,
                            size_t errOutLen);
    bool beginLocalImage_(uint32_t transactionId,
                          FirmwareUpdateTarget target,
                          size_t totalSize,
                          char* errOut,
                          size_t errOutLen);
    bool writeLocalImage_(uint32_t transactionId,
                          FirmwareUpdateTarget target,
                          const uint8_t* data,
                          size_t len,
                          size_t offset,
                          char* errOut,
                          size_t errOutLen);
    bool endLocalImage_(uint32_t transactionId,
                        FirmwareUpdateTarget target,
                        char* errOut,
                        size_t errOutLen);
    bool commitLocalRelease_(uint32_t transactionId, char* errOut, size_t errOutLen);
    bool abortLocalRelease_(uint32_t transactionId, char* errOut, size_t errOutLen);
    bool localTransactionMatches_(uint32_t transactionId) const;
    void failLocalRelease_(const char* reason);
    void resetLocalRelease_();
    bool resolveUrl_(FirmwareUpdateTarget target,
                     const char* explicitUrl,
                     char* out,
                     size_t outLen,
                     char* errOut,
                     size_t errOutLen) const;
    bool resolveUpdateUrl_(const char* path,
                           char* out,
                           size_t outLen,
                           char* errOut,
                           size_t errOutLen) const;
    bool parseUrlArg_(const CommandRequest& req, char* out, size_t outLen) const;
    void setStatus_(UpdateState state,
                    FirmwareUpdateTarget target,
                    uint8_t progress,
                    const char* msg,
                    uint32_t operationId = 0U);
    void setOtaStage_(const char* stage, uint8_t phaseProgress);
    void setError_(FirmwareUpdateTarget target, const char* msg, uint32_t operationId);
    void loadLastFailure_();
    void persistLastFailure_(FirmwareUpdateTarget target, uint32_t operationId,
                             const char* stage, const char* reason);
    bool loadReceipt_();
    bool persistReceipt_(FirmwareUpdateTarget target,
                         uint32_t operationId,
                         FirmwareUpdateReceiptState state);
    void setHmiOtaCondition_(bool active);
    void setEsp32FirmwareScreen_(bool active);
    void onProgressChunk_(uint32_t chunkBytes);
    void attachWebInterfaceSvcIfNeeded_();
    static const char* stateStr_(UpdateState s);
    static const char* targetStr_(FirmwareUpdateTarget t);

    FirmwareUpdateService firmwareUpdateSvc_{
        ServiceBinding::bind<&FirmwareUpdateModule::startUpdate_>,
        ServiceBinding::bind<&FirmwareUpdateModule::statusJson_>,
        ServiceBinding::bind<&FirmwareUpdateModule::isBusy_>,
        ServiceBinding::bind<&FirmwareUpdateModule::configJson_>,
        ServiceBinding::bind<&FirmwareUpdateModule::startManifestCheck_>,
        ServiceBinding::bind<&FirmwareUpdateModule::manifestCheckStatus_>,
        ServiceBinding::bind<&FirmwareUpdateModule::copyManifestResult_>,
        ServiceBinding::bind<&FirmwareUpdateModule::setConfig_>,
        ServiceBinding::bind<&FirmwareUpdateModule::beginLocalRelease_>,
        ServiceBinding::bind<&FirmwareUpdateModule::beginLocalImage_>,
        ServiceBinding::bind<&FirmwareUpdateModule::writeLocalImage_>,
        ServiceBinding::bind<&FirmwareUpdateModule::endLocalImage_>,
        ServiceBinding::bind<&FirmwareUpdateModule::commitLocalRelease_>,
        ServiceBinding::bind<&FirmwareUpdateModule::abortLocalRelease_>,
        this,
        ServiceBinding::bind<&FirmwareUpdateModule::displaySnapshot_>,
        ServiceBinding::bind<&FirmwareUpdateModule::localImageProgressSnapshot_>
    };
};
