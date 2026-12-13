#include "PoolDeviceModule.h"
#include "Core/SpiRamJsonDocument.h"
#include <Arduino.h>
#include <cstring>

namespace {
bool conflicts(const PoolMqttConfig& a, const PoolMqttConfig& b)
{
    return !strcmp(a.commandTopic, b.commandTopic) || !strcmp(a.stateTopic, b.stateTopic) ||
           !strcmp(a.stateTopic, b.commandTopic) || !strcmp(a.commandTopic, b.stateTopic);
}
}

void PoolDeviceModule::registerMqttEquipment_()
{
    if (!mqttSvc_ || !mqttSvc_->registerProducer || !mqttSvc_->registerInboundHandler ||
        !mqttSvc_->formatTopic || !mqttSvc_->isConnected || !mqttSvc_->enqueue) return;
    equipmentProducer_.producerId = MqttDeviceDriver::ProducerId;
    equipmentProducer_.ctx = this;
    equipmentProducer_.buildMessage = [](void* ctx, uint16_t id, MqttBuildContext& out) {
        auto& self = *static_cast<PoolDeviceModule*>(ctx);
        if (!id || id > POOL_DEVICE_MAX) return MqttBuildResult::PermanentError;
        if (!self.lockState_(0)) return MqttBuildResult::RetryLater;
        auto& slot = self.slots_[id - 1];
        auto* driver = slot.driverReady && slot.def.enabled ? slot.driver.mqtt() : nullptr;
        const auto result = driver && self.writesEnabled_ ? driver->build(out, millis())
                                                        : MqttBuildResult::NoLongerNeeded;
        self.unlockState_();
        return result;
    };
    equipmentProducer_.onMessagePublished = [](void* ctx, uint16_t id) {
        auto& self = *static_cast<PoolDeviceModule*>(ctx);
        if (!id || id > POOL_DEVICE_MAX || !self.lockState_(pdMS_TO_TICKS(20))) return;
        auto& slot = self.slots_[id - 1];
        if (auto* driver = slot.driver.mqtt()) driver->published();
        self.unlockState_();
    };
    char prefix[Limits::Mqtt::Buffers::Topic]{};
    mqttSvc_->formatTopic(mqttSvc_->ctx, "", prefix, sizeof(prefix));
    const size_t length = strlen(prefix);
    bool registered = false;
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        auto& slot = slots_[i];
        if (!slot.used || !slot.def.enabled || slot.driverConfig.capabilities.kind != PoolControlKind::Mqtt) continue;
        const auto& m = slot.driverConfig.mqtt;
        // Never allow an output to send commands to Flow.io itself or feed
        // another configured output's state through the same broker.
        if (!length || !strncmp(m.commandTopic, prefix, length) || !strncmp(m.stateTopic, prefix, length)) continue;
        bool duplicate = false;
        for (uint8_t j = 0; j < POOL_DEVICE_MAX; ++j) {
            const auto& peer = slots_[j];
            if (i != j && peer.used && peer.def.enabled && peer.driverConfig.capabilities.kind == PoolControlKind::Mqtt &&
                conflicts(m, peer.driverConfig.mqtt)) duplicate = true;
        }
        if (duplicate) continue;
        if (!registered) registered = mqttSvc_->registerProducer(mqttSvc_->ctx, &equipmentProducer_);
        if (!registered) return;
        auto& handler = slot.mqttStateHandler;
        memcpy(slot.mqttStateTopic, m.stateTopic, sizeof(slot.mqttStateTopic));
        handler.topicSuffix = slot.mqttStateTopic;
        handler.absolute = true;
        handler.ctx = this;
        handler.onMessage = [](void* ctx, const MqttInboundMessage& msg) {
            if (msg.retained || !msg.payload || !msg.topic) return;
            auto& self = *static_cast<PoolDeviceModule*>(ctx);
            if (!self.lockState_(pdMS_TO_TICKS(20))) return;
            for (uint8_t index = 0; index < POOL_DEVICE_MAX; ++index) {
                auto& s = self.slots_[index];
                if (!s.mqttRegistered || !s.driverReady || !s.def.enabled) continue;
                const auto& config = s.driverConfig.mqtt;
                if (strcmp(msg.topic, config.stateTopic)) continue;
                bool running;
                if (parsePoolMqttState(config, msg.payload, running))
                    if (auto* driver = s.driver.mqtt()) driver->observe(running, msg.receivedMs, millis());
                break;
            }
            self.unlockState_();
        };
        slot.mqttRegistered = mqttSvc_->registerInboundHandler(mqttSvc_->ctx, &handler);
    }
}
