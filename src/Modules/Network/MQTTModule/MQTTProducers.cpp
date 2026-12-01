/**
 * @file MQTTProducers.cpp
 * @brief Runtime publishers, alarm sync and producer message builders for MQTTModule.
 */

#include "MQTTModule.h"

#include "Core/BufferUsageTracker.h"
#include "Core/Services/IHmi.h"
#include <stdio.h>
#include <string.h>

bool MQTTModule::buildRemoteDisplayValue_(RemoteField field, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return false;

    bool enabled = false;
    bool connected = false;
    uint8_t protocol = 0U;
    bool active = hmiSvc_ && hmiSvc_->getRemoteDisplayStatus &&
        hmiSvc_->getRemoteDisplayStatus(hmiSvc_->ctx, &enabled, &connected, &protocol)
        && enabled && connected;
    char ip[20]{};
    if (active) {
        active = hmiSvc_->getRemoteDisplayIp &&
            hmiSvc_->getRemoteDisplayIp(hmiSvc_->ctx, ip, sizeof(ip));
    }

    char version[48]{};
    if (active && hmiSvc_->getRemoteDisplayFirmwareVersion) {
        (void)hmiSvc_->getRemoteDisplayFirmwareVersion(
            hmiSvc_->ctx, version, sizeof(version));
    }
    // This is the TFT application version (e.g. 7.0.0), not the
    // RemoteDisplay ESP32 firmware (e.g. 1.0.1). Reuse the selected HMI
    // service's already received UDP metadata; no extra UART/HTTP polling.
    char nextionVersion[32]{};
    if (active && hmiSvc_->getDisplayVersion) {
        (void)hmiSvc_->getDisplayVersion(
            hmiSvc_->ctx, nextionVersion, sizeof(nextionVersion));
    }
    char transport[8] = "none";
    if (field == RemoteField::Transport && hmiSvc_ && hmiSvc_->getDisplayTransport) {
        (void)hmiSvc_->getDisplayTransport(hmiSvc_->ctx, transport, sizeof(transport));
    }
    // Same service for both drivers: local UART or the authenticated UDP peer.
    // No additional serial or network probe is triggered by MQTT.
    char activeNextionVersion[32]{};
    if (field == RemoteField::ActiveNextionVersion &&
        hmiSvc_ && hmiSvc_->getDisplayVersion) {
        (void)hmiSvc_->getDisplayVersion(
            hmiSvc_->ctx, activeNextionVersion, sizeof(activeNextionVersion));
    }
    const char* value = "-";
    char* previous = nullptr;
    char* pending = nullptr;
    size_t pendingCap = 0U;
    switch (field) {
        case RemoteField::Ip:
            value = active ? ip : "-";
            previous = remotePublishedIp_;
            pending = remotePendingIp_;
            pendingCap = sizeof(remotePendingIp_);
            break;
        case RemoteField::Connected:
            // HA binary sensor expects True/False in existing discovery code.
            value = active ? "True" : "False";
            previous = remotePublishedConnected_;
            pending = remotePendingConnected_;
            pendingCap = sizeof(remotePendingConnected_);
            break;
        case RemoteField::Firmware:
            value = active && version[0] ? version : "-";
            previous = remotePublishedFirmware_;
            pending = remotePendingFirmware_;
            pendingCap = sizeof(remotePendingFirmware_);
            break;
        case RemoteField::NextionVersion:
            value = active && nextionVersion[0] ? nextionVersion : "-";
            previous = remotePublishedNextionVersion_;
            pending = remotePendingNextionVersion_;
            pendingCap = sizeof(remotePendingNextionVersion_);
            break;
        case RemoteField::Transport:
            value = transport;
            previous = hmiPublishedTransport_;
            pending = hmiPendingTransport_;
            pendingCap = sizeof(hmiPendingTransport_);
            break;
        case RemoteField::ActiveNextionVersion:
            value = activeNextionVersion[0] ? activeNextionVersion : "-";
            previous = hmiPublishedNextionVersion_;
            pending = hmiPendingNextionVersion_;
            pendingCap = sizeof(hmiPendingNextionVersion_);
            break;
    }
    if (!previous || strcmp(value, previous) == 0) return false;
    const int written = snprintf(out, outLen, "%s", value);
    if (written <= 0 || (size_t)written >= outLen) return false;
    // Only advance the last-published value after MQTT acknowledges the
    // message. Failed/retried jobs must not suppress a necessary update.
    if (!pending || (size_t)written >= pendingCap) return false;
    snprintf(pending, pendingCap, "%s", value);
    return true;
}

void MQTTModule::onStatusPublishedStatic_(void* ctx, uint16_t messageId)
{
    MQTTModule* self = static_cast<MQTTModule*>(ctx);
    if (self) self->onStatusPublished_(messageId);
}

void MQTTModule::onStatusPublished_(uint16_t messageId)
{
    if (messageId < StatusMsgRuntimeBase) return;
    const uint16_t idx = messageId - StatusMsgRuntimeBase;
    if (idx >= runtimePublisherCount_) return;
    const char* topic = runtimePublishers_[idx].topic;
    if (!topic) return;
    if (strcmp(topic, "rt/remotedisplay/ip") == 0) {
        snprintf(remotePublishedIp_, sizeof(remotePublishedIp_), "%s", remotePendingIp_);
    } else if (strcmp(topic, "rt/remotedisplay/connected") == 0) {
        snprintf(remotePublishedConnected_, sizeof(remotePublishedConnected_), "%s", remotePendingConnected_);
    } else if (strcmp(topic, "rt/remotedisplay/firmware_version") == 0) {
        snprintf(remotePublishedFirmware_, sizeof(remotePublishedFirmware_), "%s", remotePendingFirmware_);
    } else if (strcmp(topic, "rt/remotedisplay/nextion_version") == 0) {
        snprintf(remotePublishedNextionVersion_, sizeof(remotePublishedNextionVersion_),
                 "%s", remotePendingNextionVersion_);
    } else if (strcmp(topic, "rt/nextion/transport") == 0) {
        snprintf(hmiPublishedTransport_, sizeof(hmiPublishedTransport_), "%s", hmiPendingTransport_);
    } else if (strcmp(topic, "rt/nextion/firmware_version") == 0) {
        snprintf(hmiPublishedNextionVersion_, sizeof(hmiPublishedNextionVersion_),
                 "%s", hmiPendingNextionVersion_);
    }
}

bool MQTTModule::buildRemoteDisplayIp_(MQTTModule* self, char* out, size_t len)
{
    return self && self->buildRemoteDisplayValue_(RemoteField::Ip, out, len);
}

bool MQTTModule::buildRemoteDisplayConnected_(MQTTModule* self, char* out, size_t len)
{
    return self && self->buildRemoteDisplayValue_(RemoteField::Connected, out, len);
}

bool MQTTModule::buildRemoteDisplayFirmware_(MQTTModule* self, char* out, size_t len)
{
    return self && self->buildRemoteDisplayValue_(RemoteField::Firmware, out, len);
}

bool MQTTModule::buildRemoteDisplayNextionVersion_(MQTTModule* self, char* out, size_t len)
{
    return self && self->buildRemoteDisplayValue_(RemoteField::NextionVersion, out, len);
}

bool MQTTModule::buildHmiTransport_(MQTTModule* self, char* out, size_t len)
{
    return self && self->buildRemoteDisplayValue_(RemoteField::Transport, out, len);
}

bool MQTTModule::buildActiveNextionVersion_(MQTTModule* self, char* out, size_t len)
{
    return self && self->buildRemoteDisplayValue_(RemoteField::ActiveNextionVersion, out, len);
}

bool MQTTModule::registerRuntimeProvider(const IRuntimeSnapshotProvider* provider)
{
    return runtimeProducerCore_.registerProvider(provider);
}

bool MQTTModule::addRuntimePublisher(const char* topic,
                                     uint32_t periodMs,
                                     int qos,
                                     bool retain,
                                     bool (*build)(MQTTModule* self, char* out, size_t outLen),
                                     bool allowNoPayload,
                                     bool topicIsSuffix)
{
    if (!topic || !build) return false;
    if (runtimePublisherCount_ >= Limits::Mqtt::Capacity::MaxPublishers) return false;

    RuntimePublisher& p = runtimePublishers_[runtimePublisherCount_];
    p.used = true;
    p.messageId = (uint16_t)(StatusMsgRuntimeBase + runtimePublisherCount_);
    p.topic = topic;
    p.topicIsSuffix = topicIsSuffix;
    p.periodMs = periodMs;
    p.nextDueMs = 0;
    p.qos = (qos < 0) ? 0U : (uint8_t)qos;
    p.retain = retain;
    p.build = build;
    p.allowNoPayload = allowNoPayload;
    ++runtimePublisherCount_;
    return true;
}

void MQTTModule::tickProducers_(uint32_t nowMs)
{
    const MqttPublishProducer* snapshot[MaxProducers]{};
    uint8_t count = 0;

    portENTER_CRITICAL(&producerMux_);
    count = producerCount_;
    if (count > MaxProducers) count = MaxProducers;
    for (uint8_t i = 0; i < count; ++i) {
        snapshot[i] = producers_[i];
    }
    portEXIT_CRITICAL(&producerMux_);

    for (uint8_t i = 0; i < count; ++i) {
        const MqttPublishProducer* producer = snapshot[i];
        if (!producer || !producer->onTransportTick) continue;
        producer->onTransportTick(producer->ctx, nowMs);
    }

    if (!isConnected() || count == 0U) return;
    // Only this task grants background admissions. Advance after a successful
    // offer so an always-busy producer cannot consume every newly freed slot.
    for (uint8_t n = 0; n < count; ++n) {
        const uint8_t idx = (uint8_t)((backgroundProducerCursor_ + n) % count);
        const MqttPublishProducer* producer = snapshot[idx];
        if (producer && producer->onBackgroundTick && producer->onBackgroundTick(producer->ctx)) {
            backgroundProducerCursor_ = (uint8_t)((idx + 1U) % count);
            break;
        }
    }
}

bool MQTTModule::enqueueAck_(const char* topicSuffix,
                             const char* payload,
                             uint8_t qos,
                             bool retain,
                             MqttPublishPriority priority)
{
    if (!txStorage_ || !topicSuffix || topicSuffix[0] == '\0') return false;
    if (!payload) return false;

    AckMessage& m = txStorage_->ackMessages[ackWriteCursor_];
    ackWriteCursor_ = (uint8_t)((ackWriteCursor_ + 1U) % MaxAckMessages);

    m = AckMessage{};
    m.used = true;
    m.messageId = ackNextMessageId_;
    m.qos = qos;
    m.retain = retain;
    snprintf(m.topicSuffix, sizeof(m.topicSuffix), "%s", topicSuffix);
    snprintf(m.payload, sizeof(m.payload), "%s", payload);

    uint8_t ackUsedCount = 0U;
    for (uint8_t i = 0; i < MaxAckMessages; ++i) {
        if (txStorage_->ackMessages[i].used) ++ackUsedCount;
    }
    BufferUsageTracker::note(TrackedBufferId::MqttAckMessages,
                             (size_t)ackUsedCount * sizeof(AckMessage),
                             sizeof(txStorage_->ackMessages),
                             topicSuffix,
                             nullptr);

    ++ackNextMessageId_;
    if (ackNextMessageId_ == 0U) ++ackNextMessageId_;

    if (!enqueue(ProducerIdAck, m.messageId, priority, 0)) {
        m.used = false;
        return false;
    }
    return true;
}

void MQTTModule::enqueueAlarmFullSync_()
{
    if (!alarmSvc_ || !alarmSvc_->listIds) return;

    AlarmId ids[Limits::Alarm::MaxAlarms]{};
    const uint8_t n = alarmSvc_->listIds(alarmSvc_->ctx, ids, (uint8_t)Limits::Alarm::MaxAlarms);
    for (uint8_t i = 0; i < n; ++i) {
        const uint16_t msg = (uint16_t)(AlarmMsgStateBase + (uint16_t)ids[i]);
        (void)enqueue(ProducerIdAlarm, msg, MqttPublishPriority::High, 0);
    }
    (void)enqueue(ProducerIdAlarm, AlarmMsgMeta, MqttPublishPriority::Normal, 0);
    (void)enqueue(ProducerIdAlarm, AlarmMsgPack, MqttPublishPriority::Normal, 0);
}

MqttBuildResult MQTTModule::buildAckStatic_(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx)
{
    MQTTModule* self = static_cast<MQTTModule*>(ctx);
    return self ? self->buildAck_(messageId, buildCtx) : MqttBuildResult::PermanentError;
}

void MQTTModule::onAckPublishedStatic_(void* ctx, uint16_t messageId)
{
    MQTTModule* self = static_cast<MQTTModule*>(ctx);
    if (self) self->onAckPublished_(messageId);
}

void MQTTModule::onAckDroppedStatic_(void* ctx, uint16_t messageId)
{
    MQTTModule* self = static_cast<MQTTModule*>(ctx);
    if (self) self->onAckDropped_(messageId);
}

MqttBuildResult MQTTModule::buildStatusStatic_(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx)
{
    MQTTModule* self = static_cast<MQTTModule*>(ctx);
    return self ? self->buildStatus_(messageId, buildCtx) : MqttBuildResult::PermanentError;
}

MqttBuildResult MQTTModule::buildAlarmStatic_(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx)
{
    MQTTModule* self = static_cast<MQTTModule*>(ctx);
    return self ? self->buildAlarm_(messageId, buildCtx) : MqttBuildResult::PermanentError;
}

MqttBuildResult MQTTModule::buildAck_(uint16_t messageId, MqttBuildContext& ctx)
{
    if (!txStorage_) return MqttBuildResult::NoLongerNeeded;

    for (uint8_t i = 0; i < MaxAckMessages; ++i) {
        const AckMessage& msg = txStorage_->ackMessages[i];
        if (!msg.used || msg.messageId != messageId) continue;

        const int tw = snprintf(ctx.topic, ctx.topicCapacity, "%s/%s/%s", cfgData_.baseTopic, deviceId_, msg.topicSuffix);
        if (!(tw > 0 && (uint16_t)tw < ctx.topicCapacity)) return MqttBuildResult::PermanentError;

        const int pw = snprintf(ctx.payload, ctx.payloadCapacity, "%s", msg.payload);
        if (!(pw > 0 && (uint16_t)pw < ctx.payloadCapacity)) return MqttBuildResult::PermanentError;

        ctx.topicLen = (uint16_t)tw;
        ctx.payloadLen = (uint16_t)pw;
        ctx.qos = msg.qos;
        ctx.retain = msg.retain;
        return MqttBuildResult::Ready;
    }
    return MqttBuildResult::NoLongerNeeded;
}

void MQTTModule::onAckPublished_(uint16_t messageId)
{
    if (!txStorage_) return;

    for (uint8_t i = 0; i < MaxAckMessages; ++i) {
        AckMessage& msg = txStorage_->ackMessages[i];
        if (msg.used && msg.messageId == messageId) {
            msg.used = false;
            uint8_t ackUsedCount = 0U;
            for (uint8_t j = 0; j < MaxAckMessages; ++j) {
                if (txStorage_->ackMessages[j].used) ++ackUsedCount;
            }
            BufferUsageTracker::note(TrackedBufferId::MqttAckMessages,
                                     (size_t)ackUsedCount * sizeof(AckMessage),
                                     sizeof(txStorage_->ackMessages),
                                     "ack_free",
                                     nullptr);
            break;
        }
    }
}

void MQTTModule::onAckDropped_(uint16_t messageId)
{
    onAckPublished_(messageId);
}

MqttBuildResult MQTTModule::buildStatus_(uint16_t messageId, MqttBuildContext& ctx)
{
    if (messageId == StatusMsgOnline) {
        const int tw = snprintf(ctx.topic, ctx.topicCapacity, "%s", topicStatus_);
        if (!(tw > 0 && (uint16_t)tw < ctx.topicCapacity)) return MqttBuildResult::PermanentError;

        static const char kOnlinePayload[] = "{\"online\":true}";
        const int pw = snprintf(ctx.payload, ctx.payloadCapacity, "%s", kOnlinePayload);
        if (!(pw > 0 && (uint16_t)pw < ctx.payloadCapacity)) return MqttBuildResult::PermanentError;

        ctx.topicLen = (uint16_t)tw;
        ctx.payloadLen = (uint16_t)pw;
        ctx.qos = 1;
        ctx.retain = true;
        return MqttBuildResult::Ready;
    }

    if (messageId >= StatusMsgRuntimeBase) {
        const uint8_t idx = (uint8_t)(messageId - StatusMsgRuntimeBase);
        if (idx >= runtimePublisherCount_) return MqttBuildResult::NoLongerNeeded;

        RuntimePublisher& p = runtimePublishers_[idx];
        if (!p.used || !p.topic || !p.build) return MqttBuildResult::NoLongerNeeded;

        // Resolve the runtime suffix using the same effective MQTT base/device
        // identifiers as Home Assistant discovery. Never cache a boot-time topic.
        if (p.topicIsSuffix) formatTopic(ctx.topic, ctx.topicCapacity, p.topic);
        else snprintf(ctx.topic, ctx.topicCapacity, "%s", p.topic);
        const size_t tw = strnlen(ctx.topic, ctx.topicCapacity);
        if (!tw || tw >= ctx.topicCapacity) return MqttBuildResult::PermanentError;

        const bool ok = p.build(this, ctx.payload, ctx.payloadCapacity);
        if (!ok) {
            return p.allowNoPayload ? MqttBuildResult::NoLongerNeeded : MqttBuildResult::RetryLater;
        }

        ctx.topicLen = (uint16_t)tw;
        ctx.payloadLen = (uint16_t)strnlen(ctx.payload, ctx.payloadCapacity);
        ctx.qos = p.qos;
        ctx.retain = p.retain;
        return MqttBuildResult::Ready;
    }

    return MqttBuildResult::NoLongerNeeded;
}

MqttBuildResult MQTTModule::buildAlarm_(uint16_t messageId, MqttBuildContext& ctx)
{
    if (!alarmSvc_) return MqttBuildResult::RetryLater;

    if (messageId == AlarmMsgMeta) {
        if (!alarmSvc_->activeCount || !alarmSvc_->highestSeverity) return MqttBuildResult::PermanentError;

        const int tw = snprintf(ctx.topic, ctx.topicCapacity, "%s/%s/rt/alarms/m", cfgData_.baseTopic, deviceId_);
        if (!(tw > 0 && (uint16_t)tw < ctx.topicCapacity)) return MqttBuildResult::PermanentError;

        const uint8_t active = alarmSvc_->activeCount(alarmSvc_->ctx);
        const AlarmSeverity highest = alarmSvc_->highestSeverity(alarmSvc_->ctx);
        uint8_t resettable = 0;
        if (alarmSvc_->listIds && alarmSvc_->isResettable) {
            AlarmId ids[Limits::Alarm::MaxAlarms]{};
            const uint8_t count = alarmSvc_->listIds(alarmSvc_->ctx, ids, (uint8_t)Limits::Alarm::MaxAlarms);
            for (uint8_t i = 0; i < count; ++i) {
                if (alarmSvc_->isResettable(alarmSvc_->ctx, ids[i])) ++resettable;
            }
        }
        const int pw = snprintf(ctx.payload,
                                ctx.payloadCapacity,
                                "{\"a\":%u,\"h\":%u,\"r\":%u,\"ts\":%lu}",
                                (unsigned)active,
                                (unsigned)((uint8_t)highest),
                                (unsigned)resettable,
                                (unsigned long)millis());
        if (!(pw > 0 && (uint16_t)pw < ctx.payloadCapacity)) return MqttBuildResult::PermanentError;

        ctx.topicLen = (uint16_t)tw;
        ctx.payloadLen = (uint16_t)pw;
        ctx.qos = 0;
        ctx.retain = true;
        return MqttBuildResult::Ready;
    }

    if (messageId == AlarmMsgPack) {
        if (!alarmSvc_->buildPacked) return MqttBuildResult::PermanentError;

        const int tw = snprintf(ctx.topic, ctx.topicCapacity, "%s/%s/rt/alarms/p", cfgData_.baseTopic, deviceId_);
        if (!(tw > 0 && (uint16_t)tw < ctx.topicCapacity)) return MqttBuildResult::PermanentError;

        if (!alarmSvc_->buildPacked(alarmSvc_->ctx, ctx.payload, ctx.payloadCapacity, 8)) {
            return MqttBuildResult::RetryLater;
        }

        ctx.topicLen = (uint16_t)tw;
        ctx.payloadLen = (uint16_t)strnlen(ctx.payload, ctx.payloadCapacity);
        ctx.qos = 0;
        ctx.retain = true;
        return MqttBuildResult::Ready;
    }

    if (messageId >= AlarmMsgStateBase) {
        if (!alarmSvc_->buildAlarmState) return MqttBuildResult::PermanentError;

        const AlarmId id = (AlarmId)(messageId - AlarmMsgStateBase);

        const int tw = snprintf(ctx.topic,
                                ctx.topicCapacity,
                                "%s/%s/rt/alarms/id%u",
                                cfgData_.baseTopic,
                                deviceId_,
                                (unsigned)((uint16_t)id));
        if (!(tw > 0 && (uint16_t)tw < ctx.topicCapacity)) return MqttBuildResult::PermanentError;

        if (!alarmSvc_->buildAlarmState(alarmSvc_->ctx, id, ctx.payload, ctx.payloadCapacity)) {
            return MqttBuildResult::RetryLater;
        }

        ctx.topicLen = (uint16_t)tw;
        ctx.payloadLen = (uint16_t)strnlen(ctx.payload, ctx.payloadCapacity);
        ctx.qos = 0;
        ctx.retain = true;
        return MqttBuildResult::Ready;
    }

    return MqttBuildResult::NoLongerNeeded;
}
