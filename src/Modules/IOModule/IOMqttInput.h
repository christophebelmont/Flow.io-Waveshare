#pragma once
/**
 * @file IOMqttInput.h
 * @brief Pure helpers for I/O inputs fed by an external MQTT topic.
 *
 * Shared by the analog and digital inputs bound to the virtual "MQTT externe"
 * port. Nothing here touches hardware or the MQTT transport, so the parsing
 * and validation rules can be executed by host tests.
 */

#include <ArduinoJson.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

struct IOMqttInputConfig {
    static constexpr int32_t DefaultTimeoutS = 180;
    static constexpr int32_t MaxTimeoutS = 86400;
    // 127 bytes: the longest topic the MQTT receive queue accepts (RxTopic).
    static constexpr size_t TopicSize = 128;
    char topic[TopicSize] = {0};   // Feedback topic, absolute (no Flow.io prefix).
    char key[24] = {0};     // JSON key; empty means the raw text payload.
    int32_t timeoutS = DefaultTimeoutS;
    char on[16] = "ON";     // Digital inputs only.
    char off[16] = "OFF";
};

/** A usable topic is non-empty and free of MQTT wildcards or system topics. */
inline bool ioMqttTopicValid(const char* topic)
{
    if (!topic || !topic[0] || topic[0] == '$') return false;
    for (const char* c = topic; *c; ++c) {
        if (*c == '+' || *c == '#') return false;
    }
    return true;
}

inline bool ioMqttInputUsable(const IOMqttInputConfig& c)
{
    return ioMqttTopicValid(c.topic) && c.timeoutS >= 1 && c.timeoutS <= IOMqttInputConfig::MaxTimeoutS;
}

/** True when `topic` lives under the device's own prefix ("<prefix>/..."). */
inline bool ioMqttTopicUnderPrefix(const char* topic, const char* prefix)
{
    const size_t n = prefix ? strlen(prefix) : 0U;
    return n != 0U && topic && !strncmp(topic, prefix, n);
}

namespace ioMqttDetail {

inline bool numberFromText(const char* text, float& out)
{
    if (!text) return false;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    if (!*text) return false;
    char* end = nullptr;
    const double v = strtod(text, &end);
    if (end == text) return false;
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') ++end;
    if (*end || !isfinite(v) || fabs(v) > 3.0e38) return false;
    out = static_cast<float>(v);
    return true;
}

inline void trimInto(const char* text, char* out, size_t size)
{
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') ++text;
    size_t n = strlen(text);
    while (n && (text[n - 1] == ' ' || text[n - 1] == '\t' || text[n - 1] == '\r' || text[n - 1] == '\n')) --n;
    if (n >= size) n = size - 1U;
    memcpy(out, text, n);
    out[n] = '\0';
}

} // namespace ioMqttDetail

/** Extracts the measured value: raw text or `key` of a JSON object. */
inline bool ioMqttParseNumber(const char* payload, const char* key, float& out)
{
    if (!payload) return false;
    if (!key || !key[0]) return ioMqttDetail::numberFromText(payload, out);
    StaticJsonDocument<64> filter;
    filter[key] = true;
    StaticJsonDocument<192> doc;
    if (deserializeJson(doc, payload, DeserializationOption::Filter(filter)) || !doc.is<JsonObject>()) return false;
    const JsonVariantConst value = doc[key];
    if (value.is<const char*>()) return ioMqttDetail::numberFromText(value.as<const char*>(), out);
    if (!value.is<double>()) return false;
    const double v = value.as<double>();
    if (!isfinite(v) || fabs(v) > 3.0e38) return false;
    out = static_cast<float>(v);
    return true;
}

/** Extracts a boolean by comparing the text (or JSON scalar) to the ON/OFF values. */
inline bool ioMqttParseState(const char* payload, const IOMqttInputConfig& c, bool& out)
{
    if (!payload) return false;
    char text[32]{};
    if (!c.key[0]) {
        ioMqttDetail::trimInto(payload, text, sizeof(text));
    } else {
        StaticJsonDocument<64> filter;
        filter[c.key] = true;
        StaticJsonDocument<192> doc;
        if (deserializeJson(doc, payload, DeserializationOption::Filter(filter)) || !doc.is<JsonObject>()) return false;
        const JsonVariantConst value = doc[c.key];
        if (value.is<const char*>()) ioMqttDetail::trimInto(value.as<const char*>(), text, sizeof(text));
        else if (value.is<bool>() || value.is<double>()) {
            if (serializeJson(value, text, sizeof(text)) >= sizeof(text)) return false;
        } else return false;
    }
    if (!c.on[0] || !c.off[0]) return false;
    if (!strcasecmp(text, c.on)) { out = true; return true; }
    if (!strcasecmp(text, c.off)) { out = false; return true; }
    return false;
}

/** Freshness window; the clock wraps safely with unsigned arithmetic. */
inline bool ioMqttFresh(uint32_t nowMs, uint32_t rxMs, int32_t timeoutS)
{
    return timeoutS > 0 && static_cast<uint32_t>(nowMs - rxMs) <= static_cast<uint32_t>(timeoutS) * 1000U;
}
