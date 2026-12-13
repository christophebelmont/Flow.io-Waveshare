#pragma once
/**
 * @file IMqtt.h
 * @brief MQTT publish service interface (job-based).
 */

#include <stddef.h>
#include <stdint.h>

enum class MqttPublishPriority : uint8_t {
    Low = 0,
    Normal = 1,
    High = 2,
};

enum class MqttBuildResult : uint8_t {
    Ready = 0,
    RetryLater = 1,
    NoLongerNeeded = 2,
    PermanentError = 3,
};

enum class MqttEnqueueFlags : uint8_t {
    None = 0x00,
    SilentRejectLog = 0x01,
};

enum class MqttAdmissionClass : uint8_t { Immediate, Background };
enum class MqttAdmissionResult : uint8_t { Accepted, Deferred, Invalid };

struct MqttBuildContext {
    char* topic = nullptr;
    uint16_t topicCapacity = 0;
    char* payload = nullptr;
    uint16_t payloadCapacity = 0;
    uint16_t topicLen = 0;
    uint16_t payloadLen = 0;
    uint8_t qos = 0;
    bool retain = false;
    bool allowEmptyPayload = false;
};

struct MqttPublishProducer {
    uint8_t producerId = 0;
    void* ctx = nullptr;
    MqttBuildResult (*buildMessage)(void* ctx, uint16_t messageId, MqttBuildContext& buildCtx) = nullptr;
    void (*onMessagePublished)(void* ctx, uint16_t messageId) = nullptr;
    void (*onMessageDeferred)(void* ctx, uint16_t messageId) = nullptr;
    void (*onMessageDropped)(void* ctx, uint16_t messageId) = nullptr;
    void (*onTransportTick)(void* ctx, uint32_t nowMs) = nullptr;
    // MQTT task only: offer at most one pending background publication.
    bool (*onBackgroundTick)(void* ctx) = nullptr;
};

struct MqttInboundMessage {
    const char* topic = nullptr;
    const char* payload = nullptr;
    bool retained = false;
    uint32_t receivedMs = 0;
};

struct MqttInboundHandler {
    const char* topicSuffix = nullptr;
    void* ctx = nullptr;
    void (*onMessage)(void* ctx, const MqttInboundMessage& message) = nullptr;
    bool absolute = false; // Do not prepend the Flow.io device prefix.
};

/** @brief Service wrapper exposed by MQTTModule. */
struct MqttService {
    bool (*enqueue)(void* ctx, uint8_t producerId, uint16_t messageId, uint8_t prio, uint8_t flags);
    bool (*registerProducer)(void* ctx, const MqttPublishProducer* producer);
    void (*formatTopic)(void* ctx, const char* suffix, char* out, size_t outLen);
    bool (*isConnected)(void* ctx);
    bool (*registerInboundHandler)(void* ctx, const MqttInboundHandler* handler);
    void* ctx;
    // MQTT task only. Deferred requests remain owned by the producer.
    MqttAdmissionResult (*tryEnqueueBackground)(void* ctx, uint8_t producerId,
                                               uint16_t messageId, MqttPublishPriority priority) = nullptr;
    // Only during onTransportTick, before RX/dispatch.
    bool (*removeInbound)(void*, const MqttInboundHandler*) = nullptr;
};
