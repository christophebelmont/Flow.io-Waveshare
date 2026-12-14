#pragma once
/**
 * @file LogDispatcherModule.h
 * @brief Module that dispatches log entries to sinks.
 */
#include "Core/ModulePassive.h"
#include "Core/ServiceRegistry.h"
#include "Core/Services/ILogger.h"
#include "Core/LogHub.h"

/**
 * @brief Passive module that runs a task to consume log hub entries.
 */
class LogDispatcherModule : public ModulePassive {
public:
    /** @brief Module id. */
    static constexpr ModuleId contractId() { return ModuleId::LogDispatcher; }
    ModuleId moduleId() const override { return contractId(); }
    uint8_t taskCount() const override { return (_hub && _sinkReg) ? 1 : 0; }
    ModuleTaskSpec taskSpec(uint8_t index) const override;
    UBaseType_t taskStackCaps() const override {
        return MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    }

    /** @brief Depends on log hub. */
    static constexpr uint8_t contractDependencyCount(bool = false) { return 1; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        return ModuleId::Unknown;
    }

    /** @brief Start dispatcher task and wire sink registry. */
    void init(ConfigStore& cfg, ServiceRegistry& services) override;

private:
    static void taskFn(void* pv, TaskHealth& health);

    ServiceRegistry* _services = nullptr;
    LogHub* _hub = nullptr;
    const LogSinkRegistryService* _sinkReg = nullptr;
};
