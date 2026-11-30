#pragma once
#include <stddef.h>
#include "Core/Services/IHmi.h"

// Legacy 0.7.2 cannot pull HTTP firmware; Flow.io relays one preverified image.
bool legacyRemoteOtaStart(const char* url, const char* filename, const char* peerIp,
                          size_t size, const char* sha, const HmiService* hmi,
                          char* error, size_t errorLen);
bool legacyRemoteOtaStatus(char* out, size_t outLen);
bool legacyRemoteOtaBusy();
