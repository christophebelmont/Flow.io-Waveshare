#pragma once
/**
 * @file IOMqttInputBridge.h
 * @brief Receives external MQTT values for inputs bound to the "MQTT externe" port.
 *
 * The MQTT task stores the last parsed value; the I/O task reads it through
 * the regular analog/digital provider views, so calibration, rounding,
 * publication to Web/MQTT/HA and staleness handling stay in IOModule.
 */

#include <atomic>
#include <stdint.h>

#include "Core/Services/IMqtt.h"
#include "Core/SystemLimits.h"
#include "Modules/IOModule/IOMqttInput.h"
#include "Modules/IOModule/IOProviders/IOProviders.h"

static_assert(IOMqttInputConfig::TopicSize <= Limits::Mqtt::Buffers::RxTopic,
              "a configurable MQTT topic must fit the receive queue");

class IOMqttInputBridge {
public:
    enum class Kind : uint8_t { Analog, State };
    static constexpr uint8_t Capacity = Limits::Io::AnalogConfigSlots + Limits::Io::DigitalInputConfigSlots;

    /** Boot only: declares one input. Returns false when the table is full. */
    bool add(Kind kind, uint8_t slot, const IOMqttInputConfig& config);
    uint8_t count() const { return count_; }

    /** I/O task: binds to the MQTT service once available and refreshes subscriptions. */
    void tick(uint32_t nowMs, const MqttService* service);

    bool readAnalog(uint8_t slot, uint32_t nowMs, float& out) const;
    bool readState(uint8_t slot, uint32_t nowMs, bool& out) const;

    IOAnalogProvider analogProvider();
    IODigitalProvider stateProvider(uint8_t slot);

private:
    struct Entry {
        Kind kind = Kind::Analog;
        uint8_t slot = 0;
        bool rejected = false;
        bool registered = false;
        IOMqttInputConfig config{};
        MqttInboundHandler handler{};
        std::atomic<uint32_t> bits{0};
        std::atomic<uint32_t> rxMs{0};
        std::atomic<bool> hasValue{false};
        std::atomic<bool> parseFailLogged{false};
    };

    const Entry* find_(Kind kind, uint8_t slot) const;
    void bindAll_(const MqttService* service);
    static void onMessage_(void* ctx, const MqttInboundMessage& message);
    static bool readAnalogFn_(void* ctx, uint8_t channel, IOAnalogSample& out);
    static bool readStateFn_(void* ctx, bool& out);
    static bool beginFn_(void*) { return true; }

    Entry entries_[Capacity]{};
    uint8_t count_ = 0;
    bool bound_ = false;
    bool wasConnected_ = false;
    uint32_t lastRefreshMs_ = 0;
};
