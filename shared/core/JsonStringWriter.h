#pragma once
// Shared, allocation-free escaping for JSON string values emitted by ConfigStore.
// ArduinoJson 6 provides the same escaping behavior on classic ESP32 and ESP32-S3.
#include <stddef.h>
#include <limits.h>
#include <ArduinoJson.h>

namespace FlowJsonString {

inline int write(char* out, size_t outLen, const char* value)
{
    StaticJsonDocument<0> doc;
    // The string is referenced, not copied into a JSON memory pool.
    doc.set(value ? value : "");
    const size_t required = measureJson(doc);
    if (out && outLen > 0U) {
        const size_t written = serializeJson(doc, out, outLen - 1U);
        out[written] = '\0';
    }
    return required > (size_t)INT_MAX ? INT_MAX : (int)required;
}

} // namespace FlowJsonString
