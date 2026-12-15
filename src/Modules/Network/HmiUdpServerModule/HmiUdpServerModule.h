#pragma once
/**
 * @file HmiUdpServerModule.h
 * @brief Lightweight flow.io UDP endpoint for a remote HMI display.
 */

#include <WiFiUdp.h>
#include "Core/SpiRamObject.h"

#include "Core/Hmi/HmiUdpProtocol.h"
#include "Modules/HMIModule/Drivers/HmiDriverTypes.h"
#include "Core/Hmi/HmiUdpTiming.h"
#include "../../../../shared/hmi/HmiUdpTransport.h"
#include "Core/Module.h"
#include "Core/NvsKeys.h"
#include "Core/Services/Services.h"

class HmiUdpServerModule : public Module {
public:
    static constexpr ModuleId contractId() { return ModuleId::HmiUdpServer; }
    ModuleId moduleId() const override { return contractId(); }
    const char* taskName() const override { return "hmiudp"; }
    static constexpr uint8_t contractDependencyCount(bool = false) { return 2; }
    uint8_t dependencyCount() const override { return contractDependencyCount(); }
    ModuleId dependency(uint8_t i) const override { return contractDependency(i); }
    static constexpr ModuleId contractDependency(uint8_t i, bool = false) {
        if (i == 0) return ModuleId::LogHub;
        if (i == 1) return ModuleId::DataStore;
        return ModuleId::Unknown;
    }

    void init(ConfigStore& cfg, ServiceRegistry& services) override;
    void loop() override {}

    bool begin();
    void tick(uint32_t nowMs);

    bool isDisplayOnline() const { return displayOnline_; }
    // IP from an accepted RemoteDisplay Hello, not a local Waveshare address.
    bool copyAuthenticatedRemoteIp(char* out, size_t outLen) const;
    bool copyRemoteFirmwareVersion(char* out, size_t outLen) const;
    uint32_t remoteBootGeneration() const { return remoteBootGeneration_; }
    bool copyRemoteDisplayIdentity(HmiDisplayIdentity* out) const;
    bool isDisplaySleeping() const { return displaySleeping_; }
    bool hasDisplayVersion() const { return displayVersionDetected_; }
    const char* displayVersion() const { return displayVersion_; }
    bool isLegacyV2() const;
    bool consumeDisplayVersionChanged();
    bool consumeFullRefreshRequested();

    bool sendHomeText(HmiHomeTextField field, const char* text);
    bool sendHomeGauge(HmiHomeGaugeField field, uint16_t percent);
    bool sendHomeV2Needles(const NextionV2NeedlePublish& publish);
    bool sendHomeStateBits(uint32_t stateBits);
    bool sendSleepTimeout(uint16_t seconds);
    bool sendHomeAlarmBits(uint32_t alarmBits);

    bool sendConfigStart(const ConfigMenuView& view);
    bool sendConfigRow(uint8_t row, const ConfigMenuRowView& viewRow, ConfigMenuMode mode);
    bool sendConfigEnd(uint8_t rowCount);
    bool sendConfigViewSnapshot(const ConfigMenuView& view);

    bool sendRtcWrite(const HmiRtcDateTime& value);
    bool requestRtcRead();
    bool requestRtcRead(HmiRtcDateTime& out, uint16_t timeoutMs);

    bool pollEvent(HmiEvent& out);

private:
    static constexpr uint8_t HMI_UDP_EVENT_QUEUE_SIZE = 8;
    static constexpr uint8_t HMI_UDP_OUT_QUEUE_SIZE = 12;
    static constexpr uint8_t HMI_UDP_OUT_PAYLOAD_MAX = 64;
    static constexpr size_t HMI_UDP_LARGE_PAYLOAD_MAX = HMI_UDP_MAX_PACKET - sizeof(HmiUdpHeader);
    // Nextion sleep does not suspend the ESP32 UDP heartbeat.
    static constexpr uint32_t OfflineTimeoutMs = HmiUdpTiming::LinkTimeoutMs;
    static constexpr uint32_t SleepOfflineTimeoutMs = HmiUdpTiming::LinkTimeoutMs;
    // Without a paired peer, check the existing socket only four times/s.
    // RemoteDisplay itself announces its presence; no active discovery scan.
    static constexpr uint32_t UnpairedListenPeriodMs = 250U;
    // Retry for the lifetime of the current session. UDP has no delivery
    // guarantee; a finite retry budget can permanently lose a UI snapshot.

    struct OutPacket {
        HmiUdpMsgType type = HmiUdpMsgType::Error;
        uint8_t len = 0;
        uint8_t payload[HMI_UDP_OUT_PAYLOAD_MAX]{};
    };

    struct ConfigData {
        char token[33]{};
    } cfgData_{};

    ConfigVariable<char,0> tokenVar_{
        NVS_KEY(NvsKeys::Hmi::FlowConnectUdpToken), "token", "hmi/nextion",
        ConfigType::CharArray, cfgData_.token, ConfigPersistence::Persistent, sizeof(cfgData_.token)
    };

    WiFiUDP udp_{};
    const WifiService* wifiSvc_ = nullptr;
    DataStore* dataStore_ = nullptr;

    struct PacketBuffers {
        uint8_t rx[HMI_UDP_MAX_PACKET]{};
        uint8_t tx[HMI_UDP_MAX_PACKET]{};
        uint8_t reliablePending[HMI_UDP_MAX_PACKET]{};
        OutPacket outgoing[HMI_UDP_OUT_QUEUE_SIZE]{};
    };
    SpiRamPtr<PacketBuffers> buffers_;

    IPAddress remoteIp_{};
    IPAddress authenticatedRemoteIp_{};
    bool remoteFirmwareDetected_ = false;
    char remoteFirmwareVersion_[HMI_UDP_REMOTE_FW_VERSION_MAX]{};
    // Retained across temporary UDP disconnects; a new authenticated
    // process Hello, not a mere heartbeat, increments this generation.
    uint32_t remoteBootGeneration_ = 0U;
    uint16_t remotePort_ = HMI_UDP_PORT;
    bool started_ = false;
    bool displayOnline_ = false;
    bool displaySleeping_ = false;
    bool fullRefreshRequested_ = false;
    bool displayVersionChangedPending_ = false;
    bool displayVersionDetected_ = false;
    char displayVersion_[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    HmiDisplayIdentity remoteDisplayIdentity_{};
    bool remoteDisplayIdentityDetected_ = false;
    uint16_t txSeq_ = 1;
    uint16_t lastRxSeq_ = 0;
    bool hasLastRxSeq_ = false;
    uint16_t lastEventSeq_ = 0;
    bool hasLastEventSeq_ = false;
    uint32_t lastSeenMs_ = 0;
    uint32_t lastUnpairedListenMs_ = 0;
    bool rtcResponseReady_ = false;
    bool rtcReadInProgress_ = false;
    HmiRtcDateTime rtcResponse_{};

    HmiEvent eventQueue_[HMI_UDP_EVENT_QUEUE_SIZE]{};
    uint8_t eventHead_ = 0;
    uint8_t eventTail_ = 0;

    uint8_t outHead_ = 0;
    uint8_t outTail_ = 0;
    HmiUdpTransport::ReliableState reliable_{};

    bool sendPacket_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen, uint8_t flags = 0);
    bool sendImmediate_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen, uint8_t flags = 0);
    bool enqueueReliable_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen);
    bool sendReliableLarge_(HmiUdpMsgType type, const void* payload, size_t payloadLen);
    bool buildReliablePending_(HmiUdpMsgType type, const void* payload, size_t payloadLen);
    bool loadNextReliable_();
    static void fillConfigRowPayload_(HmiUdpConfigRowPayload& payload,
                                      uint8_t row,
                                      const ConfigMenuRowView& viewRow,
                                      ConfigMenuMode mode);
    void serviceReliableTx_(uint32_t nowMs);
    void clearReliableQueue_(bool clearPending);
    void markDisplayOffline_(const char* reason, bool clearPending);
    bool isConfigMsg_(HmiUdpMsgType type) const;
    bool shouldSuppressUiTx_() const;
    bool sendAck_(uint16_t seq);
    void readUdp_(uint32_t nowMs);
    void handlePacket_(const HmiUdpHeader& header, const uint8_t* payload, uint32_t nowMs);
    void markRemote_(uint32_t nowMs);
    bool isValidInboundMessage_(const HmiUdpHeader& header) const;
    bool pushEvent_(const HmiEvent& event);
    bool wifiConnected_() const;
    bool tokenAccepted_(uint32_t tokenCrc) const;
};
