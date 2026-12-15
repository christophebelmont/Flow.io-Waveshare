#pragma once
/**
 * @file LogSerialSinkModule.h
 * @brief Serial log sink module.
 */
#include "Core/ModulePassive.h"
#include "Core/Services/ILogger.h"
#include "Core/Services/INTP.h"     // To know if NTP is synced
#include "Core/ServiceRegistry.h"

/**
 * @brief Passive module that writes log entries to Serial.
 */
class LogSerialSinkModule : public ModulePassive {
public:
    /** @brief Module id. */
    static constexpr ModuleId contractId() { return ModuleId::LogSinkSerial; }
    ModuleId moduleId() const override { return contractId(); }

    /** @brief Depends on log hub. */
    static constexpr uint8_t contractDependencyCount(bool = false) { return 1; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        return ModuleId::Unknown;
    }

    /** @brief Register the serial log sink. */
    void init(ConfigStore& cfg, ServiceRegistry& services) override;
};
