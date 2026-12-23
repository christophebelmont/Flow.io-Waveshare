#pragma once
/**
 * @file PoolRefusalJson.h
 * @brief Shared JSON form of a refusal: written by PoolDevice, read by the local display.
 */
#include <ArduinoJson.h>
#include "PoolRefusal.h"

constexpr size_t kPoolRefusalJsonCapacity = 640;

inline void writePoolRefusalFact(JsonObject out, const PoolRefusalFact& detail)
{
    const auto rounded = [](float value) { return round(double(value) * 100.0) / 100.0; };
    out["reason"] = poolRefusalName(detail.reason);
    if (detail.device[0]) out["device"] = detail.device;
    if (isfinite(detail.value)) out["value"] = rounded(detail.value);
    if (isfinite(detail.limit)) out["limit"] = rounded(detail.limit);
}

inline void writePoolRefusalFields(JsonObject out, const PoolRefusalDetail& detail)
{
    writePoolRefusalFact(out, detail);
    if (detail.cause.reason != PoolRefusal::None) writePoolRefusalFact(out.createNestedObject("cause"), detail.cause);
}

inline void readPoolRefusalFact(JsonObjectConst in, PoolRefusalFact& out)
{
    out.reason = poolRefusalFromName(in["reason"].as<const char*>());
    strncpy(out.device, in["device"] | "", sizeof(out.device) - 1);
    out.value = in["value"] | NAN;
    out.limit = in["limit"] | NAN;
}

/** Read the refusal carried by a command reply. False when the reply explains nothing. */
inline bool readPoolRefusalReply(const char* reply, PoolRefusalDetail& out)
{
    out = PoolRefusalDetail{};
    StaticJsonDocument<kPoolRefusalJsonCapacity> doc;
    if (!reply || deserializeJson(doc, reply)) return false;
    const JsonObjectConst err = doc["err"];
    readPoolRefusalFact(err, out);
    readPoolRefusalFact(err["cause"], out.cause);
    return out.reason != PoolRefusal::None;
}
