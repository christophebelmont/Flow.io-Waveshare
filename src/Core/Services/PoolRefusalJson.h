#pragma once
/**
 * @file PoolRefusalJson.h
 * @brief Shared JSON form of a refusal: written by PoolDevice, read by the local display.
 */
#include <ArduinoJson.h>
#include "PoolRefusal.h"

constexpr size_t kPoolRefusalJsonCapacity = 384;

inline void writePoolRefusalFields(JsonObject out, const PoolRefusalDetail& detail)
{
    const auto rounded = [](float value) { return round(double(value) * 100.0) / 100.0; };
    out["reason"] = poolRefusalName(detail.reason);
    if (detail.device[0]) out["device"] = detail.device;
    if (isfinite(detail.value)) out["value"] = rounded(detail.value);
    if (isfinite(detail.limit)) out["limit"] = rounded(detail.limit);
}

/** Read the refusal carried by a command reply. False when the reply explains nothing. */
inline bool readPoolRefusalReply(const char* reply, PoolRefusalDetail& out)
{
    out = PoolRefusalDetail{};
    StaticJsonDocument<kPoolRefusalJsonCapacity> doc;
    if (!reply || deserializeJson(doc, reply)) return false;
    const JsonObjectConst err = doc["err"];
    out.reason = poolRefusalFromName(err["reason"].as<const char*>());
    if (out.reason == PoolRefusal::None) return false;
    const char* device = err["device"] | "";
    strncpy(out.device, device, sizeof(out.device) - 1);
    out.value = err["value"] | NAN;
    out.limit = err["limit"] | NAN;
    return true;
}
