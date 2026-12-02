#pragma once
#include <stddef.h>
#include "Core/Services/IHmi.h"

// Start a bounded Flow.io -> UDP-paired RemoteDisplay HTTP request.
// RemoteDisplay downloads and SHA-256-preverifies the selected TFT itself,
// then streams UART packets to the detected, or explicitly selected recovery, Nextion.
// All expensive I/O runs on a worker, never on AsyncTCP.
bool remoteNextionOtaStart(const char* url, const char* filename,
                          const char* peerIp, size_t size, const char* sha256,
                          const char* recoveryModel,
                          const HmiService* hmi, char* error, size_t errorLen);
bool remoteNextionOtaStatus(char* out, size_t outLen);
bool remoteNextionOtaBusy();
