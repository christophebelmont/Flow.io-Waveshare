#include "PoolDeviceModule.h"
#include "Core/SpiRamJsonDocument.h"
#include <Arduino.h>
#include "Core/SpiRamObject.h"
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::PoolDeviceModule)
#include "Core/ModuleLog.h"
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
        if (result != MqttBuildResult::Ready)
            LOGW("MQTT_EXT_AUDIT skipped slot=%u result=%u ready=%u enabled=%u writes=%u",
                 id-1, unsigned(result), slot.driverReady, slot.def.enabled, self.writesEnabled_);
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
    equipmentProducer_.onTransportTick = [](void* ctx, uint32_t now) {
        auto& self = *static_cast<PoolDeviceModule*>(ctx);
        if (self.mqttChanges_.load()) self.reloadMqtt_();
        // Registration is idempotent and schedules a refresh of all absolute
        // subscriptions. One refresh suffices even when several slots are lost.
        if (now - self.lastMqttRecoveryCheckMs_ < 60000U ||
            !self.mqttSvc_->isConnected(self.mqttSvc_->ctx) || !self.lockState_(0)) return;
        self.lastMqttRecoveryCheckMs_ = now;
        if (self.runtimeReady_) {
            for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
                auto& slot = self.slots_[i];
                if (!slot.mqttRegistered || !slot.driverReady || !slot.def.enabled ||
                    !slot.feedback.communicationLost || !slot.driver.mqtt()) continue;
                const bool ok = self.mqttSvc_->registerInboundHandler(self.mqttSvc_->ctx, &slot.mqttStateHandler);
                LOGW("MQTT_EXT_AUDIT refresh slot=%u topic=%s ok=%u", i, slot.mqttStateTopic, ok);
                break;
            }
        }
        self.unlockState_();
    };
    equipmentProducer_.onMessageDeferred = [](void*, uint16_t id) {
        LOGW("MQTT_EXT_AUDIT deferred owner=%u", unsigned(id));
    };
    equipmentProducer_.onMessageDropped = [](void*, uint16_t id) {
        LOGW("MQTT_EXT_AUDIT dropped owner=%u", unsigned(id));
    };
    if (!mqttSvc_->registerProducer(mqttSvc_->ctx, &equipmentProducer_)) {
        LOGE("MQTT_EXT_AUDIT producer registration failed");
        return;
    }
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        auto& slot = slots_[i];
        if (!slot.used || !slot.def.enabled || slot.driverConfig.capabilities.kind != PoolControlKind::Mqtt) continue;
        slot.mqttRegistered = bindMqtt_(i, slot.driverConfig.mqtt);
    }
}

bool PoolDeviceModule::bindMqtt_(uint8_t i, const PoolMqttConfig& m)
{
    auto& slot = slots_[i];
    char prefix[Limits::Mqtt::Buffers::Topic]{};
    mqttSvc_->formatTopic(mqttSvc_->ctx, "", prefix, sizeof(prefix));
    const size_t length = strlen(prefix);
    // Never allow an output to send commands to Flow.io itself or feed
    // another configured output's state through the same broker.
    if (!length || !strncmp(m.commandTopic, prefix, length) || !strncmp(m.stateTopic, prefix, length)) return false;
    bool duplicate = false;
    for (uint8_t j = 0; j < POOL_DEVICE_MAX; ++j) {
        const auto& peer = slots_[j];
        if (i != j && peer.used && peer.def.enabled && peer.driverConfig.capabilities.kind == PoolControlKind::Mqtt &&
            conflicts(m, peer.driverConfig.mqtt)) duplicate = true;
    }
    if (duplicate) return false;
    if (slot.mqttRegistered) {
        if (!strcmp(slot.mqttStateTopic, m.stateTopic)) return true;
        if (!mqttSvc_->removeInbound || !mqttSvc_->removeInbound(mqttSvc_->ctx, &slot.mqttStateHandler)) return false;
        slot.mqttRegistered = false;
    }
    auto& handler = slot.mqttStateHandler;
    memcpy(slot.mqttStateTopic, m.stateTopic, sizeof(slot.mqttStateTopic));
    handler.topicSuffix = slot.mqttStateTopic;
    handler.absolute = true;
    handler.ctx = this;
    handler.onMessage = [](void* ctx, const MqttInboundMessage& msg) {
        if (!msg.payload || !msg.topic) return;
        LOGI("MQTT_EXT_AUDIT rx topic=%s retained=%u bytes=%u age=%lu", msg.topic, msg.retained,
             unsigned(strlen(msg.payload)), (unsigned long)(millis() - msg.receivedMs));
        if (msg.retained) return;
        auto& self = *static_cast<PoolDeviceModule*>(ctx);
        if (!self.lockState_(pdMS_TO_TICKS(20))) {
            LOGW("MQTT_EXT_AUDIT rx ignored: state lock timeout");
            return;
        }
        for (uint8_t index = 0; index < POOL_DEVICE_MAX; ++index) {
            auto& s = self.slots_[index];
            if (!s.mqttRegistered || !s.driverReady || !s.def.enabled) continue;
            const auto& config = s.driverConfig.mqtt;
            if (strcmp(msg.topic, config.stateTopic)) continue;
            bool running = false;
            const bool parsed = parsePoolMqttState(config, msg.payload, running);
            LOGI("MQTT_EXT_AUDIT slot=%u key=%s parsed=%u run=%u rev=%lu", index,
                 config.stateKey, parsed, running, (unsigned long)s.revision);
            if (parsed)
                if (auto* driver = s.driver.mqtt()) driver->observe(running, msg.receivedMs, millis());
            break;
        }
        self.unlockState_();
    };
    const bool ok = mqttSvc_->registerInboundHandler(mqttSvc_->ctx, &handler);
    LOGI("MQTT_EXT_AUDIT bind slot=%u ok=%u cmd=%s state=%s timeout=%lu", i, ok,
         m.commandTopic, m.stateTopic, (unsigned long)m.timeoutSec);
    return ok;
}

// Runs between dispatches on the MQTT task, so no old build callback can
// acknowledge the replacement driver. Keep hardware reservations until reboot.
void PoolDeviceModule::reloadMqtt_()
{
    auto next = makeSpiRamObject<PoolDriverConfig>();
    if (!next || !lockState_(0)) return;
    if (!runtimeReady_) { unlockState_(); return; }
    const auto changes = mqttChanges_.exchange(0);
    for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
        if (!(changes & (1U << i))) continue;
        auto& s = slots_[i];
        if (!s.used || !s.def.enabled || !parsePoolDriverConfig(s.driverJson, *next, nullptr, 0)) continue;
        pendingMqtt_ &= ~(1U << i);
        const auto old = s.driverConfig.capabilities.kind;
        const auto kind = next->capabilities.kind;
        if (!poolBinaryControl(old) || !poolBinaryControl(kind) ||
            (old != PoolControlKind::Mqtt && kind != PoolControlKind::Mqtt)) continue;
        const auto& m = next->mqtt;
        const auto& prior = s.driverConfig.mqtt;
        const bool sameRoute = old == kind && s.driverReady && !strcmp(prior.commandTopic, m.commandTopic)
            && !strcmp(prior.stateTopic, m.stateTopic);
        LOGI("MQTT_EXT_AUDIT config slot=%u kind=%u->%u mirror=%u->%u timeout=%lu->%lu", i,
             unsigned(old), unsigned(kind), s.driverConfig.mirror, next->mirror,
             (unsigned long)prior.timeoutSec, (unsigned long)m.timeoutSec);
        if (!sameRoute && (s.desiredOn || s.effective.running || s.actualOn ||
            s.overrideTimer.active() || s.overrideTimer.pendingSave() ||
            (s.driverReady && s.feedback.hasObservation && !s.feedback.observedValid))) {
            LOGW("MQTT_EXT_AUDIT slot=%u pending until stopped", i);
            pendingMqtt_ |= 1U << i;
            continue;
        }
        const IoId output = IO_ID_DO_BASE + i;
        if ((kind == PoolControlKind::Relay && next->outputs[0] != output) ||
            (old == PoolControlKind::Relay && s.driverReady && s.ioId != output)) {
            LOGW("MQTT_EXT_AUDIT slot=%u remapped hardware requires restart", i);
            continue;
        }
        if (((next->mirror && !s.driverConfig.mirror) || kind == PoolControlKind::Relay) &&
            (!ioSvc_->claimOutputs || !ioSvc_->writeDigital ||
             ioSvc_->claimOutputs(ioSvc_->ctx, &output, 1, i + 1) != IO_OK)) {
            LOGW("MQTT_EXT_AUDIT slot=%u port unavailable", i);
            continue;
        }
        if ((s.driverConfig.mirror && !next->mirror) || (old == PoolControlKind::Relay && s.driverReady)) {
            if (!ioSvc_->writeDigital || ioSvc_->writeDigital(ioSvc_->ctx, output, false, millis(), i + 1) != IO_OK) {
                LOGW("MQTT_EXT_AUDIT slot=%u failed to release relay", i);
                continue;
            }
        }
        if (kind == PoolControlKind::Mqtt) {
            if (!bindMqtt_(i, m)) {
                LOGW("MQTT_EXT_AUDIT slot=%u binding rejected", i);
                continue;
            }
            s.mqttRegistered = true;
        } else if (s.mqttRegistered) {
            if (!mqttSvc_->removeInbound || !mqttSvc_->removeInbound(mqttSvc_->ctx, &s.mqttStateHandler)) continue;
            s.mqttRegistered = false;
        }
        if (sameRoute) {
            s.driver.mqtt()->updateSettings(m);
            s.driverConfig = *next;
        } else {
            s.driverConfig = *next;
            s.ioId = kind == PoolControlKind::Relay ? output : IO_ID_INVALID;
            auto& driver = s.driver.configure(kind);
            if (auto* mqtt = s.driver.mqtt()) mqtt->attach(mqttSvc_);
            s.driverReady = driver.begin(*next, ioSvc_, serialSvc_, i + 1);
            s.desired = s.effective = {false, next->capabilities.startup};
            s.feedback = driver.readState();
            s.revision = 0;
            s.bootResumePending = false;
            if (auto* mqtt = s.driver.mqtt()) mqtt->waitForFirstRequest();
        }
        if (s.driverReady) s.driverError[0] = 0;
        LOGI("MQTT_EXT_AUDIT applied slot=%u ready=%u same_route=%u", i, s.driverReady, sameRoute);
    }
    unlockState_();
}
