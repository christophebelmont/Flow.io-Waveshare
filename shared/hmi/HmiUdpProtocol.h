#pragma once
/**
 * @file HmiUdpProtocol.h
 * @brief UDP framing/CRC API shared by Flow.io and RemoteDisplay.
 *
 * The packed on-the-wire definitions live in HmiWireTypes.h.
 * Keep this public include path stable for existing modules.
 */
#include "Modules/HMIModule/Drivers/HmiDriverTypes.h"
#include "HmiWireTypes.h"

uint16_t hmiUdpCrc16(const uint8_t* data, size_t len, uint16_t seed = 0xFFFFU);
uint32_t hmiUdpTokenCrc(const char* token);
bool hmiUdpBuildPacket(uint8_t* out,
                       size_t outCapacity,
                       size_t& outLen,
                       HmiUdpMsgType type,
                       uint16_t seq,
                       uint16_t ack,
                       uint8_t flags,
                       const void* payload,
                       size_t payloadLen);
bool hmiUdpValidatePacket(const uint8_t* data, size_t len, const HmiUdpHeader*& header, const uint8_t*& payload);
void hmiUdpEventToPayload(const HmiEvent& event, HmiUdpEventPayload& out);
void hmiUdpPayloadToEvent(const HmiUdpEventPayload& payload, HmiEvent& out);
void hmiUdpRtcToPayload(const HmiRtcDateTime& rtc, HmiUdpRtcPayload& out);
void hmiUdpPayloadToRtc(const HmiUdpRtcPayload& payload, HmiRtcDateTime& out);
