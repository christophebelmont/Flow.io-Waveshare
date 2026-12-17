#include "IOMqttInputBridge.h"

#include <Arduino.h>
#include <string.h>

#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::IOModule)
#include "Core/ModuleLog.h"

namespace {
constexpr uint32_t RefreshPeriodMs = 60000U;
}

bool IOMqttInputBridge::add(Kind kind, uint8_t slot, const IOMqttInputConfig& config)
{
    if (count_ >= Capacity) return false;
    Entry& e = entries_[count_++];
    e.kind = kind;
    e.slot = slot;
    e.config = config;
    return true;
}

const IOMqttInputBridge::Entry* IOMqttInputBridge::find_(Kind kind, uint8_t slot) const
{
    for (uint8_t i = 0; i < count_; ++i) {
        if (entries_[i].kind == kind && entries_[i].slot == slot) return &entries_[i];
    }
    return nullptr;
}

void IOMqttInputBridge::onMessage_(void* ctx, const MqttInboundMessage& message)
{
    Entry* e = static_cast<Entry*>(ctx);
    if (!e || !message.payload) return;
    // Retained values are accepted: their age counts from reception.
    uint32_t bits = 0;
    if (e->kind == Kind::Analog) {
        float v = 0.0f;
        if (!ioMqttParseNumber(message.payload, e->config.key, v)) {
            if (!e->parseFailLogged.exchange(true))
                LOGW("MQTT input a%02u: payload not understood (key='%s')", unsigned(e->slot), e->config.key);
            return;
        }
        static_assert(sizeof(bits) == sizeof(v), "float bits");
        memcpy(&bits, &v, sizeof(bits));
    } else {
        bool on = false;
        if (!ioMqttParseState(message.payload, e->config, on)) {
            if (!e->parseFailLogged.exchange(true))
                LOGW("MQTT input i%02u: payload not understood (key='%s')", unsigned(e->slot), e->config.key);
            return;
        }
        bits = on ? 1U : 0U;
    }
    e->bits.store(bits);
    e->rxMs.store(millis());
    if (!e->hasValue.exchange(true))
        LOGI("MQTT input %c%02u: first value received", e->kind == Kind::Analog ? 'a' : 'i', unsigned(e->slot));
}

void IOMqttInputBridge::bindAll_(const MqttService* service)
{
    char prefix[Limits::Mqtt::Buffers::Topic]{};
    service->formatTopic(service->ctx, "", prefix, sizeof(prefix));
    for (uint8_t i = 0; i < count_; ++i) {
        Entry& e = entries_[i];
        e.rejected = !ioMqttInputUsable(e.config) || ioMqttTopicUnderPrefix(e.config.topic, prefix);
        for (uint8_t j = 0; j < count_ && !e.rejected; ++j) {
            if (j != i && !strcmp(entries_[j].config.topic, e.config.topic)) e.rejected = true;
        }
        if (e.rejected) {
            LOGW("MQTT input %c%02u rejected: invalid, duplicate or Flow.io topic",
                 e.kind == Kind::Analog ? 'a' : 'i', unsigned(e.slot));
            continue;
        }
        e.handler.topicSuffix = e.config.topic;
        e.handler.absolute = true;
        e.handler.ctx = &e;
        e.handler.onMessage = &IOMqttInputBridge::onMessage_;
        e.registered = service->registerInboundHandler(service->ctx, &e.handler);
        LOGI("MQTT input %c%02u subscribe '%s': %s", e.kind == Kind::Analog ? 'a' : 'i', unsigned(e.slot),
             e.config.topic, e.registered ? "ok" : "FAILED");
    }
    bound_ = true;
}

void IOMqttInputBridge::tick(uint32_t nowMs, const MqttService* service)
{
    if (!count_ || !service || !service->registerInboundHandler || !service->formatTopic ||
        !service->isConnected) return;
    if (!bound_) bindAll_(service);
    const bool connected = service->isConnected(service->ctx);
    // Re-registering an absolute handler schedules a refresh of every absolute
    // subscription, so one call after a reconnect (or periodically while
    // waiting for a first value) is enough.
    bool waiting = false;
    for (uint8_t i = 0; i < count_; ++i) waiting |= entries_[i].registered && !entries_[i].hasValue.load();
    const bool reconnected = connected && !wasConnected_;
    wasConnected_ = connected;
    if (!connected) return;
    if (!reconnected && !(waiting && uint32_t(nowMs - lastRefreshMs_) >= RefreshPeriodMs)) return;
    lastRefreshMs_ = nowMs;
    for (uint8_t i = 0; i < count_; ++i) {
        if (!entries_[i].registered) continue;
        if (!service->registerInboundHandler(service->ctx, &entries_[i].handler))
            LOGW("MQTT input subscription refresh failed");
        break;
    }
}

bool IOMqttInputBridge::readAnalog(uint8_t slot, uint32_t nowMs, float& out) const
{
    const Entry* e = find_(Kind::Analog, slot);
    if (!e || !e->registered || !e->hasValue.load() ||
        !ioMqttFresh(nowMs, e->rxMs.load(), e->config.timeoutS)) return false;
    const uint32_t bits = e->bits.load();
    memcpy(&out, &bits, sizeof(out));
    return true;
}

bool IOMqttInputBridge::readState(uint8_t slot, uint32_t nowMs, bool& out) const
{
    const Entry* e = find_(Kind::State, slot);
    if (!e || !e->registered || !e->hasValue.load() ||
        !ioMqttFresh(nowMs, e->rxMs.load(), e->config.timeoutS)) return false;
    out = e->bits.load() != 0U;
    return true;
}

bool IOMqttInputBridge::readAnalogFn_(void* ctx, uint8_t channel, IOAnalogSample& out)
{
    float v = 0.0f;
    if (!ctx || !static_cast<const IOMqttInputBridge*>(ctx)->readAnalog(channel, millis(), v)) return false;
    out = IOAnalogSample{};
    out.value = v;
    return true;
}

bool IOMqttInputBridge::readStateFn_(void* ctx, bool& out)
{
    // Digital providers carry the entry itself; resolve through the owner-less entry.
    const Entry* e = static_cast<const Entry*>(ctx);
    if (!e || !e->registered || !e->hasValue.load() ||
        !ioMqttFresh(millis(), e->rxMs.load(), e->config.timeoutS)) return false;
    out = e->bits.load() != 0U;
    return true;
}

IOAnalogProvider IOMqttInputBridge::analogProvider()
{
    IOAnalogProvider provider{};
    provider.ctx = this;
    provider.beginFn = &IOMqttInputBridge::beginFn_;
    provider.readFn = &IOMqttInputBridge::readAnalogFn_;
    return provider;
}

IODigitalProvider IOMqttInputBridge::stateProvider(uint8_t slot)
{
    IODigitalProvider provider{};
    const Entry* e = find_(Kind::State, slot);
    provider.ctx = const_cast<Entry*>(e);
    provider.beginFn = &IOMqttInputBridge::beginFn_;
    provider.readFn = &IOMqttInputBridge::readStateFn_;
    return provider;
}
