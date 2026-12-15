#pragma once
/**
 * @file EventBusModule.h
 * @brief Active module hosting the EventBus task/dispatch loop.
 */
#include "Core/Module.h"
#include "Core/Services/Services.h"
#include "Core/EventBus/EventBus.h"

/**
 * @brief Active module that owns the EventBus instance.
 */
class EventBusModule : public Module {
public:
    /** @brief Module id. */
    static constexpr ModuleId contractId() { return ModuleId::EventBus; }
    ModuleId moduleId() const override { return contractId(); }
    /** @brief Task name. */
    const char* taskName() const override { return "EventBus"; }
    /** @brief Pin control-path module on core 1. */
    BaseType_t taskCore() const override { return 1; }
    TaskTimingContract taskTiming() const override { return {TaskCadence::Periodic, EVENTBUS_DISPATCH_WARN_US + 5000U}; }
    uint8_t taskCount() const override { return 1; }

    /** @brief EventBus depends on log hub. */
    static constexpr uint8_t contractDependencyCount(bool = false) { return 1; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        return ModuleId::Unknown;
    }
    /** @brief Initialize and register EventBus service. */
    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    /** @brief Wire startup notifications once every module finished config loading. */
    void onStart(ConfigStore& cfg, ServiceRegistry& services) override;
    /** @brief Dispatch events from the queue. */
    void loop() override;

    /** @brief Stack size override. */
    uint16_t taskStackSize() const override { return 3584; }
    /** @brief Task priority override. */
    UBaseType_t taskPriority() const override { return 1; }

private:
    DataStore* dataStore_ = nullptr;
    bool systemStartedPending_ = true;
    EventBus _bus;
    EventBusService _svc { &_bus };

    const LogHubService* logHub = nullptr;
};
