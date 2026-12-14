#pragma once
/**
 * @file ConfigStoreModule.h
 * @brief Module that exposes ConfigStore service.
 */
#include "Core/EventBus/EventPayloads.h"
#include "Core/Module.h"
#include "Core/ServiceBinding.h"
#include "Core/Services/Services.h"
#include <freertos/queue.h>

/**
 * @brief Config module wiring JSON services and serialized NVS persistence.
 */
class ConfigStoreModule : public Module {
public:
    /** @brief Module id. */
    static constexpr ModuleId contractId() { return ModuleId::ConfigStore; }
    ModuleId moduleId() const override { return contractId(); }
    const char* taskName() const override { return "cfg.persist"; }
    BaseType_t taskCore() const override { return 0; }
    uint16_t taskStackSize() const override { return Limits::Config::PersistenceTaskStackSize; }
    TaskTimingContract taskTiming() const override { return {TaskCadence::EventDriven}; }
    uint8_t taskCount() const override { return 1; }

    /** @brief Config module depends on log hub. */
    static constexpr uint8_t contractDependencyCount(bool = false) { return 1; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) { return (i == 0) ? ModuleId::LogHub : ModuleId::Unknown; }

    /** @brief Register config services. */
    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void loop() override;

private:
    enum class PersistenceOp : uint8_t {
        WriteBlob,
        EraseKey,
        PersistFloat
    };

    struct PersistenceRequest {
        PersistenceOp op = PersistenceOp::EraseKey;
        PersistenceReceipt* receipt = nullptr;
        char key[Limits::MaxNvsKeyLen + 1] = {0};
        uint16_t len = 0;
        uint8_t bytes[Limits::Config::Capacity::RuntimeBlobAsyncMax] = {0};
        float floatValue = 0.0f;
        uint8_t moduleId = (uint8_t)ConfigModuleId::Unknown;
        uint8_t localBranchId = ConfigBranchRef::UnknownLocalBranch;
        char moduleName[sizeof(ConfigChangedPayload::module)] = {0};
    };

    static constexpr uint8_t kPersistenceQueueLen = Limits::Config::Capacity::PersistenceQueueLen;
    static constexpr size_t kPersistenceBlobMax = Limits::Config::Capacity::RuntimeBlobAsyncMax;

    ConfigStore* registry = nullptr;
    ServiceRegistry* services_ = nullptr;
    const LogHubService* logHub = nullptr;
    const ActivityLogService* activityLog_ = nullptr;
    QueueHandle_t persistenceQ_ = nullptr;
    StaticQueue_t persistenceQStatic_{};
    uint8_t* persistenceQStorage_ = nullptr;
    bool persistenceQStorageInPsram_ = false;

    bool applyJson_(const char* json);
    void emitApplyJsonActivity_(const char* json);
    void toJson_(char* out, size_t outLen);
    bool toJsonModule_(const char* module, char* out, size_t outLen, bool* truncated);
    size_t listModules_(const char** out, size_t max);
    bool erase_();
    bool readRuntimeBlob_(const char* key, void* out, size_t outLen, size_t* actualLen);
    bool writeRuntimeBlob_(const char* key, const void* value, size_t len);
    bool eraseKey_(const char* key);
    bool writeRuntimeBlobAsync_(const char* key, const void* value, size_t len);
    bool writeRuntimeBlobTracked_(const char* key, const void* value, size_t len, PersistenceReceipt* receipt);
    bool eraseKeyAsync_(const char* key);
    bool persistFloatAsync_(const char* key,
                            float value,
                            const char* moduleName,
                            uint8_t moduleId,
                            uint8_t localBranchId);
    bool enqueuePersistence_(const PersistenceRequest& req);
    void processPersistence_(const PersistenceRequest& req);

    bool visitValues_(const char* module, const char* key, ConfigReadVisitor visitor, void* context) {
        return registry && registry->visitValues(module, key, visitor, context);
    }
    ConfigStoreService svc_{
        ServiceBinding::bind<&ConfigStoreModule::applyJson_>,
        ServiceBinding::bind<&ConfigStoreModule::toJson_>,
        ServiceBinding::bind<&ConfigStoreModule::toJsonModule_>,
        ServiceBinding::bind<&ConfigStoreModule::listModules_>,
        ServiceBinding::bind<&ConfigStoreModule::erase_>,
        ServiceBinding::bind<&ConfigStoreModule::readRuntimeBlob_>,
        ServiceBinding::bind<&ConfigStoreModule::writeRuntimeBlob_>,
        ServiceBinding::bind<&ConfigStoreModule::eraseKey_>,
        ServiceBinding::bind<&ConfigStoreModule::writeRuntimeBlobAsync_>,
        ServiceBinding::bind<&ConfigStoreModule::eraseKeyAsync_>,
        ServiceBinding::bind<&ConfigStoreModule::persistFloatAsync_>,
        this,
        ServiceBinding::bind<&ConfigStoreModule::writeRuntimeBlobTracked_>,
        ServiceBinding::bind<&ConfigStoreModule::visitValues_>
    };
};
