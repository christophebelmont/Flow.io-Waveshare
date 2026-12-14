#pragma once
// Optional verbose Modbus Web diagnostics:
// PlatformIO build_flags = -DFLOW_MODBUS_VERBOSE_DIAGNOSTICS=1
#ifndef FLOW_MODBUS_VERBOSE_DIAGNOSTICS
#define FLOW_MODBUS_VERBOSE_DIAGNOSTICS 0
#endif
/**
 * @brief Flow.io lifecycle adapter for three Modbus TCP listeners.
 * Disabled by default until ports have valid explicit configuration.
 */
#include "Core/Module.h"
#include "Core/Log.h"
#include "Core/PerformanceDiagnostics.h"
#include <esp_heap_caps.h>
#include "Core/Services/IModbusMaster.h"
#include "Core/Services/INetworkAccess.h"
#include "Core/Services/IFirmwareUpdate.h"
#include "Core/Services/IHA.h"
#include "Modules/Network/MQTTModule/MqttConfigRouteProducer.h"
#include "Modules/Network/ModbusTcpServerModule/ModbusTcpLineResolver.h"
#include "Modules/Network/ModbusTcpServerModule/ModbusTcpSocketServer.h"

class PoolDeviceModule;

class ModbusTcpServerModule : public Module {
public:
    static constexpr ModuleId contractId() { return ModuleId::ModbusTcpServer; }
    ModuleId moduleId() const override { return contractId(); }
    const char* taskName() const override { return "modbustcp"; }
    // HA discovery is optional; retain initialization order when HA is registered.
    void setHaDependencyEnabled(bool enabled) { haDependencyEnabled_ = enabled; }
    static constexpr uint8_t contractDependencyCount(bool haEnabled) { return haEnabled ? 5 : 4; }
    uint8_t dependencyCount() const override { return contractDependencyCount(haDependencyEnabled_); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i, haDependencyEnabled_); }
    static constexpr ModuleId contractDependency(uint8_t i, bool haEnabled) {
        if (i == 0) return ModuleId::Io;
        if (i == 1) return ModuleId::PoolDevice;
        if (i == 2) return ModuleId::Wifi;
        if (i == 3) return ModuleId::Mqtt;
        if (i == 4 && haEnabled) return ModuleId::Ha;
        return ModuleId::Unknown;
    }
    uint8_t taskCount() const override { return 1; }
    // Keep the network task stack in internal RAM, with ~1 KiB more margin.
    uint16_t taskStackSize() const override { return 5120; }
    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void onConfigLoaded(ConfigStore& cfg, ServiceRegistry&) override;
    void onStart(ConfigStore&, ServiceRegistry&) override {
        // Wait for an actual station/Ethernet IP before binding sockets.
        // Never expose the unauthenticated Modbus protocol on provisioning AP.
        eligible_ = master_ && master_->submit && master_->poll;
    }
    void loop() override {
        const uint32_t now = millis();
        const NetworkAccessService* network =
            registry_ ? registry_->get<NetworkAccessService>(ServiceId::NetworkAccess) : nullptr;
        const bool stationConnected = network && network->mode &&
            network->mode(network->ctx) == NetworkAccessMode::Station;
        // Sample network/RS485 pressure even if no TCP listener can start.
        // Important: early returns for disabled ports or no station IP must
        // not suppress OTA-NET diagnostics. Core 1; updater runs on core 0.
        if (!fwUpdateSvc_ && registry_) {
            fwUpdateSvc_ = registry_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        const bool otaBusy = fwUpdateSvc_ && fwUpdateSvc_->isBusy &&
                             fwUpdateSvc_->isBusy(fwUpdateSvc_->ctx);
        if (otaBusy != otaTraceActive_) {
            otaTraceActive_ = otaBusy;
            if (otaBusy) {
                otaResumePending_ = false;
                otaBusySinceMs_ = now;
                lastOtaTraceMs_ = now -
                    (FLOW_MODBUS_VERBOSE_DIAGNOSTICS ? 5000U : 60000U);
                otaTickMaxUs_ = 0U;
                otaSlowTicks_ = 0U;
            } else {
                otaBusySinceMs_ = 0U;
                if (otaQuiesced_) {
                    otaQuiesced_ = false;
                    otaResumePending_ = true;
                    // "pending" means OTA released the lock, not yet listening.
                    Log::info(kLogModule_,
                              "[MODBUS-TCP] ota_priority=0 resume_pending=1 pool=%u",
                              (unsigned)server_.psramFrameBytes());
                }
                Serial.printf("[OTA-NET] ms=%lu stage=load_end core=%d\n",
                              (unsigned long)now, (int)xPortGetCoreID());
                Log::info(kLogModule_, "[OTA-NET] stage=load_end ms=%lu listen=%u pool=%u",
                          (unsigned long)now, running_ ? 1U : 0U,
                          (unsigned)server_.psramFrameBytes());
            }
        }
        if (otaBusy) {
            if (uint32_t(now - lastOtaTraceMs_) >=
                (FLOW_MODBUS_VERBOSE_DIAGNOSTICS ? 5000U : 60000U)) {
                lastOtaTraceMs_ = now;
                // The Web log already carries bounded [OTA-NET]/[OTA-TCP]
                // diagnostics. Avoid the redundant 384-byte Serial formatting
                // buffer and additional UART work on a task with tight stack.
                // Web diagnostics must run even without an enabled TCP port.
                logWebSnapshot_(now, stationConnected, true);
                otaTickMaxUs_ = 0U;
                otaSlowTicks_ = 0U;
            }
        }

        // OTA takes absolute priority over the optional TCP/RTU gateway.
        // A short manifest check usually completes below this debounce, so
        // it need not disconnect production clients just for a version query.
        // Never service/admit TCP clients while OTA is busy, even during
        // the first 300 ms. Reconnecting peers cannot enter the Modbus
        // application; after debounce, stop() closes the TCP listeners and
        // existing clients once, while keeping frame buffers in PSRAM.
        if (otaBusy) {
            if (uint32_t(now - otaBusySinceMs_) >= 300U && !otaQuiesced_) {
                otaQuiesced_ = true;
                if (running_) {
                    server_.stop();
                    running_ = false;
                    ++otaSuspensions_; // Actual client/listener shutdown.
                }
                Log::warn(kLogModule_,
                          "[MODBUS-TCP] ota_priority=1 paused=1 pool=%u",
                          (unsigned)server_.psramFrameBytes());
            }
            return;
        }

        // A 60-second baseline remains visible with all three ports disabled.
        // The first snapshot is published immediately after task startup.
        if (!otaBusy && (lastWebDiagnosticsMs_ == 0U ||
                         uint32_t(now - lastWebDiagnosticsMs_) >= 60000U)) {
            lastWebDiagnosticsMs_ = now;
            logWebSnapshot_(now, stationConnected, false);
        }
        if (!eligible_) return;
        if (!stationConnected) {
            if (running_) {
                server_.stop();
                running_ = false;
                Log::warn(kLogModule_, "[MODBUS-TCP] listeners_stopped reason=station_lost pool=%u",
                          (unsigned)server_.psramFrameBytes());
            }
            return;
        }
        if (!running_) {
            bool enabled = false;
            for (uint8_t i = 0; i < ModbusTcpServer::kPortCount; ++i)
                enabled = enabled || configs_[i].enabled;
            if (!enabled) return;
            // Retry unavailable external RAM slowly; avoid heap/log spam.
            if (lastPsramStartFailureMs_ &&
                uint32_t(now - lastPsramStartFailureMs_) < 10000U) return;
            const bool reusedPool = server_.frameStorageReady();
            if (!server_.beginDetailed(*master_, &ModbusTcpServer::LineResolver::resolveDetailedStatic, &resolver_)) {
                lastPsramStartFailureMs_ = now ? now : 1U;
                // Keep failure alerts bounded to one per minute in Web logs.
                if (!psramFailureReported_ ||
                    uint32_t(now - lastPsramFailureWebMs_) >= 60000U) {
                    psramFailureReported_ = true;
                    lastPsramFailureWebMs_ = now;
                    Log::warn(kLogModule_,
                              "[MODBUS-PSRAM] alloc_failed bytes=%u psram_free=%lu internal=%lu",
                              (unsigned)(2U * ModbusTcpServer::kMaxClients * ModbusTcpAdu::kMaxAdu),
                              (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                              (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
                }
                return;
            }
            lastPsramStartFailureMs_ = 0U;
            psramFailureReported_ = false;
            running_ = true;
            if (otaResumePending_) {
                otaResumePending_ = false;
                ++otaResumptions_; // Actual listener reopen, not just OTA unlock.
                // Report recovery only after SocketServer::begin() succeeded.
                Log::info(kLogModule_,
                          "[MODBUS-TCP] resume_ready=1 ports=%u%u%u pool=%u",
                          configs_[0].enabled ? 1U : 0U,
                          configs_[1].enabled ? 1U : 0U,
                          configs_[2].enabled ? 1U : 0U,
                          (unsigned)server_.psramFrameBytes());
            }
            Log::info(kLogModule_,
                      "[MODBUS-PSRAM] pool_ready bytes=%u reused=%u internal=%lu psram=%lu",
                      (unsigned)server_.psramFrameBytes(), reusedPool ? 1U : 0U,
                      (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                      (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        }
#if FLOW_PERFORMANCE_DIAGNOSTICS
        const uint32_t tickStartedUs = micros();
#endif
        server_.tick(now);
#if FLOW_PERFORMANCE_DIAGNOSTICS
        const uint32_t elapsedUs = uint32_t(micros() - tickStartedUs);
        if (elapsedUs > tickMaxUs_) tickMaxUs_ = elapsedUs;
        if (elapsedUs >= 5000U) ++slowTicks_;
        if (otaBusy) {
            if (elapsedUs > otaTickMaxUs_) otaTickMaxUs_ = elapsedUs;
            if (elapsedUs >= 5000U) ++otaSlowTicks_;
        }
#endif

        if (uint32_t(now - lastDiagnosticsMs_) < 60000U) return;
        lastDiagnosticsMs_ = now;
        ModbusMasterStats queue{};
        if (master_ && master_->stats) (void)master_->stats(master_->ctx, &queue);
        const uint32_t freeInternal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        const uint32_t largestInternal = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        const uint32_t minInternal = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
        const uint32_t fragEstimate = freeInternal ?
            100U - (largestInternal * 100U / freeInternal) : 0U;
        const uint32_t freePsram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        const uint32_t largestPsram = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
        const uint32_t stackWatermark = uxTaskGetStackHighWaterMark(nullptr);
#if FLOW_PERFORMANCE_DIAGNOSTICS
        // Upstream /wslog tick instrumentation retained for verbose builds.
#if FLOW_MODBUS_VERBOSE_DIAGNOSTICS
        Log::info(kLogModule_, "[MODBUS-TICK] max_us=%lu slow_5ms=%lu",
                  (unsigned long)tickMaxUs_, (unsigned long)slowTicks_);
#endif
        Serial.printf("[MODBUS-TCP] tick_max_us=%lu tick_slow_5ms=%lu\n",
            (unsigned long)tickMaxUs_, (unsigned long)slowTicks_);
        tickMaxUs_ = 0U;
        slowTicks_ = 0U;
#endif
        Serial.printf("[MODBUS-PSRAM] active_frame_bytes=%u ready=%u\n",
                      (unsigned)server_.psramFrameBytes(), server_.frameStorageReady() ? 1U : 0U);
        Serial.printf("[MODBUS-TCP] heap_internal=%lu min_internal=%lu largest_internal=%lu frag_est_percent=%lu psram=%lu largest_psram=%lu stack_hwm=%lu rtu_queue=%u rtu_peak=%u rtu_rejected=%lu rtu_crc=%lu rtu_timeouts=%lu\n",
            (unsigned long)freeInternal, (unsigned long)minInternal,
            (unsigned long)largestInternal, (unsigned long)fragEstimate,
            (unsigned long)freePsram, (unsigned long)largestPsram,
            (unsigned long)stackWatermark, (unsigned)queue.queued,
            (unsigned)queue.queuedPeak, (unsigned long)queue.queueRejected,
            (unsigned long)queue.crcErrors, (unsigned long)queue.timeouts);
        for (uint8_t i = 0; i < ModbusTcpServer::kPortCount; ++i) {
            const auto& p = server_.stats(i);
            Serial.printf("[MODBUS-TCP] port=%u clients=%u peak_clients=%u requests=%lu replies=%lu exceptions=%lu silent=%lu crc=%lu timeouts=%lu rejected=%lu idle_reclaimed=%lu peer_closed=%lu ka_setup_errors=%lu resolver_fail=%lu rx_bytes=%lu rx_errors=%lu tx_bytes=%lu tx_retry=%lu tx_errors=%lu tcp_max_ms=%lu rtu_queue_max_ms=%lu rtu_response_max_ms=%lu\n",
                (unsigned)ModbusTcpServer::kPorts[i], (unsigned)p.activeClients,
                (unsigned)p.maxActiveClients, (unsigned long)p.received,
                (unsigned long)p.completed, (unsigned long)p.exceptionsSent,
                (unsigned long)p.silentFailures, (unsigned long)p.crcErrors,
                (unsigned long)p.timeouts, (unsigned long)p.connectionsRejected,
                (unsigned long)p.idleReclaimed, (unsigned long)p.peerClosed,
                (unsigned long)p.keepaliveSetupFailures, (unsigned long)p.resolverFailures,
                (unsigned long)p.tcpBytesReceived, (unsigned long)p.rxErrors,
                (unsigned long)p.tcpBytesSent, (unsigned long)p.txWouldBlock, (unsigned long)p.txErrors,
                (unsigned long)p.responseTimeMaxMs, (unsigned long)p.queueWaitMaxMs,
                (unsigned long)p.rtuResponseMaxMs);
        }
    }
    // MQTT JSON extension retains the existing numeric settings used by HA.
    // Called by the standard MqttConfigRouteProducer (no second publisher).
    static MqttBuildResult buildConfigMqtt_(void* owner, uint16_t messageId,
                                           MqttBuildContext& ctx);
    void setPoolDeviceModule(PoolDeviceModule* devices);
    /** Read ConfigStore settings (applied to listeners after a restart). */
    bool readPort(uint8_t index, ModbusTcpServer::PortConfig& out) const;
    /** Listener settings currently applied (may differ from staged ConfigStore values). */
    bool readActivePort(uint8_t index, ModbusTcpServer::PortConfig& out) const {
        if (!ModbusTcpServer::validPortIndex(index)) return false;
        out = configs_[index];
        return ModbusTcpServer::validConfig(index, out);
    }
    /** Get a serial device selectable in the web interface. */
    bool serialDeviceInfo(uint16_t id, SerialLineProfile& line,
                          char* label, size_t labelCapacity,
                          uint8_t* slaveAddress = nullptr) const;
    bool running() const { return running_; }
    bool schedulerStats(ModbusMasterStats& out) const {
        return master_ && master_->stats && master_->stats(master_->ctx, &out);
    }
    bool configurePort(uint8_t index, const ModbusTcpServer::PortConfig& config) {
        if (running_ || !ModbusTcpServer::validConfig(index, config)) return false;
        configs_[index] = config;
        resolver_.configure(index, config);
        server_.configure(index, config);
        return true;
    }
    const ModbusTcpServer::PortStats& portStats(uint8_t index) const {
        return server_.stats(index);
    }
private:
    bool haDependencyEnabled_ = true;
    static constexpr LogModuleId kLogModule_ = (LogModuleId)LogModuleIdValue::ModbusTcpServerModule;
    void logWebSnapshot_(uint32_t now, bool stationConnected, bool otaBusy);
    // Each TCP port is one native ConfigStore module. Keys remain under the
    // 15-character NVS limit; the old mbtcp0..2 blobs are migration-only.
    // Store module names now match the Web/Nextion physical tree.
    // The persistent keys are deliberately new (no old port settings imported).
    static constexpr const char* kConfigModules_[3] = {
        "network/modbus-tcp/502", "network/modbus-tcp/503", "network/modbus-tcp/504"
    };
    static constexpr const char* kConfigKeys_[3][7] = {
        {"n502mode","n502dev","n502baud","n502par","n502stop","n502tmo","n502err"},
        {"n503mode","n503dev","n503baud","n503par","n503stop","n503tmo","n503err"},
        {"n504mode","n504dev","n504baud","n504par","n504stop","n504tmo","n504err"}
    };
    struct ConfigPort {
        uint8_t mode = 0; // 0=None; 1=Flow.io equipment; 2=manual RTU
        uint16_t deviceId = 0;
        int32_t baud = 9600;
        uint8_t parity = 0;
        uint8_t stopBits = 1;
        int32_t timeoutMs = 3000;
        uint8_t errorMode = 0;

        ConfigVariable<uint8_t,0> modeVar;
        ConfigVariable<uint16_t,0> deviceVar;
        ConfigVariable<int32_t,0> baudVar;
        ConfigVariable<uint8_t,0> parityVar;
        ConfigVariable<uint8_t,0> stopBitsVar;
        ConfigVariable<int32_t,0> timeoutVar;
        ConfigVariable<uint8_t,0> errorVar;

        ConfigPort(const char* module, const char* const keys[7])
            : modeVar{keys[0],"mode",module,ConfigType::UInt8,&mode,ConfigPersistence::Persistent,0},
              deviceVar{keys[1],"device_id",module,ConfigType::UInt16,&deviceId,ConfigPersistence::Persistent,0},
              baudVar{keys[2],"baud",module,ConfigType::Int32,&baud,ConfigPersistence::Persistent,0},
              parityVar{keys[3],"parity",module,ConfigType::UInt8,&parity,ConfigPersistence::Persistent,0},
              stopBitsVar{keys[4],"stop_bits",module,ConfigType::UInt8,&stopBits,ConfigPersistence::Persistent,0},
              timeoutVar{keys[5],"timeout_ms",module,ConfigType::Int32,&timeoutMs,ConfigPersistence::Persistent,0},
              errorVar{keys[6],"error_mode",module,ConfigType::UInt8,&errorMode,ConfigPersistence::Persistent,0} {}
    };
    ConfigPort portSettings_[3] = {
        {kConfigModules_[0], kConfigKeys_[0]},
        {kConfigModules_[1], kConfigKeys_[1]},
        {kConfigModules_[2], kConfigKeys_[2]}
    };
    static bool validateConfigCandidate_(void* context, const ConfigCandidate& candidate);
    ModbusTcpServer::PortConfig fromSettings_(uint8_t index) const;
    MqttConfigRouteProducer* cfgMqttPub_ = nullptr;
    static ModbusTcpServer::ResolveStatus lookupDeviceDetailed_(
        void* context, uint16_t deviceId,
        SerialLineProfile& out, uint8_t& slaveAddress);
    PoolDeviceModule* devices_ = nullptr;
    ServiceRegistry* registry_ = nullptr;
    const ModbusMasterService* master_ = nullptr;
    ModbusTcpServer::LineResolver resolver_{};
    ModbusTcpServer::SocketServer server_{};
    ModbusTcpServer::PortConfig configs_[ModbusTcpServer::kPortCount]{};
    // Last counters reported in periodic Web warnings (not reset on OTA).
    struct ReportedErrors {
        uint32_t rxErrors = 0U;
        uint32_t txErrors = 0U;
        uint32_t invalidTcpAdus = 0U;
        uint32_t resolverFailures = 0U;
        uint32_t silentFailures = 0U;
        uint32_t connectionsRejected = 0U;
        uint32_t keepaliveSetupFailures = 0U;
    };
    ReportedErrors lastReportedErrors_[ModbusTcpServer::kPortCount]{};
    bool running_ = false;
    bool eligible_ = false;
    uint32_t lastPsramStartFailureMs_ = 0U;
    uint32_t lastDiagnosticsMs_ = 0U;
    uint32_t lastWebDiagnosticsMs_ = 0U;
    // Per-task diagnostic gating; counters remain cumulative.
    uint32_t lastWebSummaryMs_ = 0U;
    uint32_t lastWebMemoryMs_ = 0U;
    bool otaStateReported_ = false;
    bool lastReportedOtaBusy_ = false;
    bool lastReportedOtaPending_ = false;
    uint32_t lastReportedOtaSuspensions_ = 0U;
    uint32_t lastReportedOtaResumptions_ = 0U;
    uint32_t lastPsramFailureWebMs_ = 0U;
    bool psramFailureReported_ = false;
    uint32_t tickMaxUs_ = 0U;
    uint32_t slowTicks_ = 0U;
    // Diagnostic state, touched only from the modbustcp task.
    const FirmwareUpdateService* fwUpdateSvc_ = nullptr;
    bool otaTraceActive_ = false;
    bool otaQuiesced_ = false;
    bool otaResumePending_ = false;
    uint32_t otaSuspensions_ = 0U; // Cumulative since boot, actual shutdowns.
    uint32_t otaResumptions_ = 0U; // Cumulative since boot, actual reopenings.
    uint32_t otaBusySinceMs_ = 0U;
    uint32_t lastOtaTraceMs_ = 0U;
    uint32_t otaTickMaxUs_ = 0U;
    uint32_t otaSlowTicks_ = 0U;
};
