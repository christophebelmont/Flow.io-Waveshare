#include "Modules/Network/HmiUdpServerModule/HmiUdpServerModule.h"
#include "Core/Hmi/HmiUdpConfigTitle.h"
#include "Modules/HMIModule/Drivers/NextionDisplayIdentity.h"

#include <string.h>
#include <stdio.h>
#include <WiFi.h>
#include "Modules/Network/WifiModule/WifiRuntime.h"

#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::HmiUdpServerModule)
#include "Core/ModuleLog.h"

namespace {

static bool versionMajorEquals_(const char* version, uint8_t expected)
{
    if (!version || version[0] < '0' || version[0] > '9') return false;
    uint16_t major = 0U;
    size_t pos = 0U;
    while (version[pos] >= '0' && version[pos] <= '9') {
        major = (uint16_t)(major * 10U + (uint16_t)(version[pos] - '0'));
        if (major > 99U) return false;
        ++pos;
    }
    return pos > 0U && version[pos] == '.' && major == expected;
}

} // namespace

void HmiUdpServerModule::init(ConfigStore& cfg, ServiceRegistry& services)
{
    if (!buffers_) buffers_ = makeSpiRamObject<PacketBuffers>();
    if (!buffers_) LOGE("HMI UDP packet buffer PSRAM allocation failed");
    else LOGI("HMI UDP packet buffers bytes=%u memory=psram", (unsigned)sizeof(PacketBuffers));
    cfg.registerVar(tokenVar_);
    wifiSvc_ = services.get<WifiService>(ServiceId::Wifi);
    const DataStoreService* dsSvc = services.get<DataStoreService>(ServiceId::DataStore);
    dataStore_ = dsSvc ? dsSvc->store : nullptr;
}

bool HmiUdpServerModule::begin()
{
    if (!buffers_) return false;
    if (!wifiConnected_()) {
        if (started_) {
            udp_.stop();
            started_ = false;
            LOGW("HMI UDP socket stopped because network is offline");
        }
        // Do not retain a stale authenticated IP / OTA endpoint across network loss.
        if (displayOnline_) markDisplayOffline_("network-offline", true);
        return false;
    }
    if (started_) return true;

    if (!udp_.begin(HMI_UDP_PORT)) {
        LOGW("HMI UDP begin failed port=%u", (unsigned)HMI_UDP_PORT);
        return false;
    }
    started_ = true;
    LOGD("HMI UDP server listening port=%u", (unsigned)HMI_UDP_PORT);
    return true;
}

void HmiUdpServerModule::tick(uint32_t nowMs)
{
    if (!begin()) return;
    // The RemoteDisplay periodically broadcasts Hello until paired.
    // Wait passively on our already bound UDP port, with bounded idle work;
    // after pairing poll normally for responsive buttons and OTA messages.
    if (!displayOnline_) {
        if (lastUnpairedListenMs_ != 0U &&
            (uint32_t)(nowMs - lastUnpairedListenMs_) < UnpairedListenPeriodMs) return;
        lastUnpairedListenMs_ = nowMs;
    }
    readUdp_(nowMs);
    serviceReliableTx_(nowMs);
    const uint32_t offlineTimeout = displaySleeping_ ? SleepOfflineTimeoutMs : OfflineTimeoutMs;
    if (displayOnline_ && HmiUdpTransport::elapsed(nowMs, lastSeenMs_, offlineTimeout)) {
        markDisplayOffline_("heartbeat-timeout", true);
        // A WiFiUDP socket can stop receiving after an interface transition or
        // a long period without a peer. Rebind at lease expiry so the next
        // broadcast Hello can always establish a fresh session.
        udp_.stop();
        started_ = false;
        if (!begin()) {
            LOGW("HMI UDP socket rebind failed after heartbeat timeout");
        } else {
            LOGW("HMI UDP socket reset after display link loss (heartbeat timeout)");
        }
    }
}

bool HmiUdpServerModule::consumeFullRefreshRequested()
{
    const bool requested = fullRefreshRequested_;
    fullRefreshRequested_ = false;
    return requested;
}

bool HmiUdpServerModule::consumeDisplayVersionChanged()
{
    const bool changed = displayVersionChangedPending_;
    displayVersionChangedPending_ = false;
    return changed;
}

bool HmiUdpServerModule::isLegacyV2() const
{
    return displayVersionDetected_ && versionMajorEquals_(displayVersion_, 2U);
}

bool HmiUdpServerModule::sendHomeText(HmiHomeTextField field, const char* text)
{
    if (shouldSuppressUiTx_()) return true;
    HmiUdpHomeTextPayload payload{};
    payload.field = (uint8_t)field;
    hmiUdpCopyText(payload.text, sizeof(payload.text), text);
    return sendPacket_(HmiUdpMsgType::HomeText, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendHomeGauge(HmiHomeGaugeField field, uint16_t percent)
{
    if (shouldSuppressUiTx_()) return true;
    HmiUdpHomeGaugePayload payload{};
    payload.field = (uint8_t)field;
    payload.percent = percent;
    return sendPacket_(HmiUdpMsgType::HomeGauge, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendHomeV2Needles(const NextionV2NeedlePublish& publish)
{
    if (shouldSuppressUiTx_()) return true;
    HmiUdpHomeV2NeedlesPayload payload{};
    if (publish.ph) payload.flags |= HMI_UDP_V2_NEEDLE_PH;
    if (publish.orp) payload.flags |= HMI_UDP_V2_NEEDLE_ORP;
    if (publish.psi) payload.flags |= HMI_UDP_V2_NEEDLE_PSI;
    payload.phNeedle = publish.phNeedle;
    payload.orpNeedle = publish.orpNeedle;
    payload.psiNeedle = publish.psiNeedle;
    return sendPacket_(HmiUdpMsgType::HomeV2Needles, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendHomeStateBits(uint32_t stateBits)
{
    if (shouldSuppressUiTx_()) return true;
    if (!started_ || !displayOnline_ || !wifiConnected_()) return true;
    HmiUdpStateBitsPayload payload{};
    payload.stateBits = stateBits;
    const bool ok = sendPacket_(HmiUdpMsgType::HomeStateBits, &payload, sizeof(payload), HMI_UDP_FLAG_ACK_REQUIRED);
    if (ok) {
        LOGD("HMI UDP send HomeStateBits stateBits=0x%08lX", (unsigned long)stateBits);
    }
    return ok;
}

bool HmiUdpServerModule::sendSleepTimeout(uint16_t seconds)
{
    // Unlike Home traffic, settings must reach an asleep screen.
    HmiUdpSleepTimeoutPayload payload{seconds};
    return sendPacket_(HmiUdpMsgType::SleepTimeout, &payload, sizeof(payload), HMI_UDP_FLAG_ACK_REQUIRED);
}

bool HmiUdpServerModule::sendHomeAlarmBits(uint32_t alarmBits)
{
    if (shouldSuppressUiTx_()) return true;
    HmiUdpAlarmBitsPayload payload{};
    payload.alarmBits = alarmBits;
    return sendPacket_(HmiUdpMsgType::HomeAlarmBits, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendConfigStart(const ConfigMenuView& view)
{
    if (shouldSuppressUiTx_()) return true;
    clearReliableQueue_(true);
    HmiUdpConfigStartPayload payload{};
    payload.page = (uint8_t)(view.pageIndex + 1U);
    payload.pageCount = view.pageCount;
    payload.contextRef = view.contextRef;
    if (view.canHome) payload.flags |= HMI_UDP_CONFIG_VIEW_CAN_HOME;
    if (view.canBack) payload.flags |= HMI_UDP_CONFIG_VIEW_CAN_BACK;
    if (view.canValidate) payload.flags |= HMI_UDP_CONFIG_VIEW_CAN_VALIDATE;
    if (view.isHome) payload.flags |= HMI_UDP_CONFIG_VIEW_IS_HOME;
    HmiUdpConfigTitle::format(payload.title, sizeof(payload.title), view.breadcrumb);
    return enqueueReliable_(HmiUdpMsgType::ConfigStart, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendConfigRow(uint8_t row, const ConfigMenuRowView& viewRow, ConfigMenuMode mode)
{
    if (shouldSuppressUiTx_()) return true;
    HmiUdpConfigRowPayload payload{};
    fillConfigRowPayload_(payload, row, viewRow, mode);
    return enqueueReliable_(HmiUdpMsgType::ConfigRow, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendConfigEnd(uint8_t rowCount)
{
    if (shouldSuppressUiTx_()) return true;
    HmiUdpConfigEndPayload payload{};
    payload.rowCount = rowCount;
    return enqueueReliable_(HmiUdpMsgType::ConfigEnd, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendConfigViewSnapshot(const ConfigMenuView& view)
{
    if (shouldSuppressUiTx_()) return true;
    HmiUdpConfigViewSnapshotPayload payload{};
    payload.page = (uint8_t)(view.pageIndex + 1U);
    payload.pageCount = view.pageCount;
    payload.rowCount = view.rowCountOnPage;
    payload.mode = (uint8_t)view.mode;
    payload.contextRef = view.contextRef;
    if (view.canHome) payload.flags |= HMI_UDP_CONFIG_VIEW_CAN_HOME;
    if (view.canBack) payload.flags |= HMI_UDP_CONFIG_VIEW_CAN_BACK;
    if (view.canValidate) payload.flags |= HMI_UDP_CONFIG_VIEW_CAN_VALIDATE;
    if (view.isHome) payload.flags |= HMI_UDP_CONFIG_VIEW_IS_HOME;
    HmiUdpConfigTitle::format(payload.title, sizeof(payload.title), view.breadcrumb);
    for (uint8_t i = 0; i < HMI_UDP_CONFIG_SNAPSHOT_ROWS; ++i) {
        fillConfigRowPayload_(payload.rows[i], i, view.rows[i], view.mode);
    }
    return sendReliableLarge_(HmiUdpMsgType::ConfigViewSnapshot, &payload, sizeof(payload));
}

bool HmiUdpServerModule::sendRtcWrite(const HmiRtcDateTime& value)
{
    if (shouldSuppressUiTx_()) return false;
    HmiUdpRtcPayload payload{};
    hmiUdpRtcToPayload(value, payload);
    return sendPacket_(HmiUdpMsgType::RtcWrite, &payload, sizeof(payload), HMI_UDP_FLAG_ACK_REQUIRED);
}

bool HmiUdpServerModule::requestRtcRead()
{
    if (displaySleeping_) return false;
    return sendPacket_(HmiUdpMsgType::RtcReadRequest, nullptr, 0U, HMI_UDP_FLAG_ACK_REQUIRED);
}

bool HmiUdpServerModule::requestRtcRead(HmiRtcDateTime& out, uint16_t timeoutMs)
{
    out = HmiRtcDateTime{};
    rtcResponseReady_ = false;
    rtcResponse_ = HmiRtcDateTime{};
    if (!requestRtcRead()) return false;

    rtcReadInProgress_ = true;
    if (displayOnline_) lastSeenMs_ = millis();
    const uint32_t start = millis();
    while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs) {
        const uint32_t now = millis();
        readUdp_(now);
        serviceReliableTx_(now);
        if (rtcResponseReady_) {
            out = rtcResponse_;
            rtcResponseReady_ = false;
            rtcReadInProgress_ = false;
            return true;
        }
        delay(1);
    }
    rtcReadInProgress_ = false;
    return false;
}

bool HmiUdpServerModule::pollEvent(HmiEvent& out)
{
    return HmiUdpTransport::dequeue(eventQueue_, eventHead_, eventTail_, out);
}

bool HmiUdpServerModule::sendPacket_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen, uint8_t flags)
{
    if ((flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U) {
        return enqueueReliable_(type, payload, payloadLen);
    }
    return sendImmediate_(type, payload, payloadLen, flags);
}

bool HmiUdpServerModule::sendImmediate_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen, uint8_t flags)
{
    if (!started_ || !displayOnline_ || !wifiConnected_()) return false;
    size_t packetLen = 0;
    if (!hmiUdpBuildPacket(buffers_->tx, sizeof(buffers_->tx), packetLen, type, txSeq_++,
                           lastRxSeq_, flags, payload, payloadLen)) return false;
    return HmiUdpTransport::send(udp_, remoteIp_, remotePort_, buffers_->tx, packetLen).ok(packetLen);
}

bool HmiUdpServerModule::enqueueReliable_(HmiUdpMsgType type, const void* payload, uint8_t payloadLen)
{
    if (!started_ || !displayOnline_ || !wifiConnected_()) return false;
    if (payloadLen > HMI_UDP_OUT_PAYLOAD_MAX || (payloadLen && !payload)) return false;

    if (type == HmiUdpMsgType::HomeStateBits || type == HmiUdpMsgType::SleepTimeout) {
        uint8_t idx = outTail_;
        while (idx != outHead_) {
            OutPacket& queued = buffers_->outgoing[idx];
            if (queued.type == type) {
                queued.len = payloadLen;
                if (payloadLen > 0U && payload) {
                    memcpy(queued.payload, payload, payloadLen);
                }
                return true;
            }
            idx = HmiUdpTransport::nextIndex(idx, buffers_->outgoing);
        }
    }

    OutPacket pkt{};
    pkt.type = type;
    pkt.len = payloadLen;
    if (payloadLen) memcpy(pkt.payload, payload, payloadLen);
    if (!HmiUdpTransport::push(buffers_->outgoing, outHead_, outTail_, pkt)) {
        LOGW("HMI UDP reliable TX queue full type=%s len=%u", hmiUdpMessageName(type), (unsigned)payloadLen);
        return false;
    }
    return true;
}

bool HmiUdpServerModule::sendReliableLarge_(HmiUdpMsgType type, const void* payload, size_t payloadLen)
{
    if (!started_ || !displayOnline_ || !wifiConnected_()) return false;
    if (payloadLen > HMI_UDP_LARGE_PAYLOAD_MAX) return false;
    if (payloadLen > 0U && !payload) return false;

    if (reliable_.len > 0U) {
        const size_t pendingPayloadLen = reliable_.len > sizeof(HmiUdpHeader)
            ? reliable_.len - sizeof(HmiUdpHeader)
            : 0U;
        const uint8_t* pendingPayload = buffers_->reliablePending + sizeof(HmiUdpHeader);
        const bool samePending = reliable_.type == type &&
                                 pendingPayloadLen == payloadLen &&
                                 (payloadLen == 0U || memcmp(pendingPayload, payload, payloadLen) == 0);
        if (samePending) {
            LOGD("HMI UDP reliable large duplicate suppressed type=%u seq=%u len=%u",
                 (unsigned)type,
                 (unsigned)reliable_.seq,
                 (unsigned)payloadLen);
            return true;
        }

        LOGD("HMI UDP reliable large busy type=%u pending=%u seq=%u len=%u",
             (unsigned)type,
             (unsigned)reliable_.type,
             (unsigned)reliable_.seq,
             (unsigned)payloadLen);
        return false;
    }

    clearReliableQueue_(false);
    if (!buildReliablePending_(type, payload, payloadLen)) return false;
    serviceReliableTx_(millis());
    return reliable_.len > 0U;
}

bool HmiUdpServerModule::buildReliablePending_(HmiUdpMsgType type, const void* payload, size_t payloadLen)
{
    return reliable_.prepare(buffers_->reliablePending, sizeof(buffers_->reliablePending),
                             type, txSeq_, lastRxSeq_, payload, payloadLen);
}

bool HmiUdpServerModule::loadNextReliable_()
{
    if (reliable_.len || outHead_ == outTail_) return false;
    const OutPacket& pkt = buffers_->outgoing[outTail_];
    if (!buildReliablePending_(pkt.type, pkt.len ? pkt.payload : nullptr, pkt.len)) return false;
    HmiUdpTransport::pop(buffers_->outgoing, outHead_, outTail_);
    return true;
}

void HmiUdpServerModule::serviceReliableTx_(uint32_t nowMs)
{
    if (!started_ || !displayOnline_ || !wifiConnected_()) return;
    if (!reliable_.len) (void)loadNextReliable_();
    if (!reliable_.due(nowMs)) return;
    if (HmiUdpTransport::send(udp_, remoteIp_, remotePort_, buffers_->reliablePending,
                              reliable_.len).ok(reliable_.len)) {
        reliable_.sent(nowMs);
        LOGD("HMI UDP reliable TX type=%s seq=%u attempt=%u len=%u",
             hmiUdpMessageName(reliable_.type), (unsigned)reliable_.seq,
             (unsigned)reliable_.attempts, (unsigned)reliable_.len);
    }
}

void HmiUdpServerModule::clearReliableQueue_(bool clearPending)
{
    HmiUdpTransport::clearQueue(outHead_, outTail_);
    if (clearPending) reliable_.resetSession(false);
}

bool HmiUdpServerModule::copyAuthenticatedRemoteIp(char* out, size_t outLen) const
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    if (!displayOnline_ || !started_ || !wifiConnected_()
        || authenticatedRemoteIp_[0] == 0U) return false;
    // Do not publish a stale accepted address if any subsequent UDP peer
    // has replaced the current packet source.
    for (uint8_t i = 0U; i < 4U; ++i) {
        if (remoteIp_[i] != authenticatedRemoteIp_[i]) return false;
    }
    const int n = snprintf(out, outLen, "%u.%u.%u.%u",
                           (unsigned)authenticatedRemoteIp_[0],
                           (unsigned)authenticatedRemoteIp_[1],
                           (unsigned)authenticatedRemoteIp_[2],
                           (unsigned)authenticatedRemoteIp_[3]);
    return n > 0 && (size_t)n < outLen;
}

bool HmiUdpServerModule::copyRemoteDisplayIdentity(HmiDisplayIdentity* out) const
{
    if (!out || !displayOnline_ || !started_ || !wifiConnected_()
        || !remoteDisplayIdentityDetected_ || authenticatedRemoteIp_[0] == 0U
        || remoteIp_ != authenticatedRemoteIp_) return false;
    *out = remoteDisplayIdentity_;
    return true;
}

bool HmiUdpServerModule::copyRemoteFirmwareVersion(char* out, size_t outLen) const
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    char authenticatedIp[16]{};
    if (!remoteFirmwareDetected_ ||
        !copyAuthenticatedRemoteIp(authenticatedIp, sizeof(authenticatedIp))) return false;
    const int n = snprintf(out, outLen, "%s", remoteFirmwareVersion_);
    return n > 0 && (size_t)n < outLen;
}

void HmiUdpServerModule::markDisplayOffline_(const char* reason, bool clearPending)
{
    const bool wasOnline = displayOnline_;
    displayOnline_ = false;
    displaySleeping_ = false;
    displayVersionDetected_ = false;
    displayVersion_[0] = '\0';
    authenticatedRemoteIp_ = IPAddress();
    remoteFirmwareDetected_ = false;
    remoteFirmwareVersion_[0] = '\0';
    remoteDisplayIdentity_ = HmiDisplayIdentity{};
    remoteDisplayIdentityDetected_ = false;
    clearReliableQueue_(clearPending);
    if (wasOnline) {
        LOGI("HMI UDP display offline reason=%s", reason && reason[0] ? reason : "unknown");
    }
}

bool HmiUdpServerModule::isConfigMsg_(HmiUdpMsgType type) const
{
    return type == HmiUdpMsgType::ConfigStart ||
           type == HmiUdpMsgType::ConfigRow ||
           type == HmiUdpMsgType::ConfigEnd ||
           type == HmiUdpMsgType::ConfigValues ||
           type == HmiUdpMsgType::ConfigViewSnapshot;
}

bool HmiUdpServerModule::shouldSuppressUiTx_() const
{
    return displaySleeping_;
}

bool HmiUdpServerModule::sendAck_(uint16_t seq)
{
    if (!started_ || !buffers_) return false;
    size_t packetLen = 0;
    const uint16_t ackSeq = txSeq_++;
    if (!HmiUdpTransport::buildAck(buffers_->tx, sizeof(buffers_->tx), packetLen, ackSeq, seq)) {
        LOGI("HMI UDP ACK TX build failed type=%u seq=%u ack=%u flags=%u src=%u.%u.%u.%u:%u dst=%u.%u.%u.%u:%u pending=%u",
             (unsigned)HmiUdpMsgType::Ack, (unsigned)ackSeq, (unsigned)seq, (unsigned)HMI_UDP_FLAG_IS_ACK,
             (unsigned)WiFi.localIP()[0], (unsigned)WiFi.localIP()[1], (unsigned)WiFi.localIP()[2], (unsigned)WiFi.localIP()[3], (unsigned)HMI_UDP_PORT,
             (unsigned)remoteIp_[0], (unsigned)remoteIp_[1], (unsigned)remoteIp_[2], (unsigned)remoteIp_[3], (unsigned)remotePort_, (unsigned)reliable_.seq);
        return false;
    }
    const auto result = HmiUdpTransport::send(udp_, remoteIp_, remotePort_, buffers_->tx, packetLen);
    const bool began = result.began;
    const size_t written = result.written;
    const int ended = result.ended;
    const bool sent = result.ok(packetLen);
    const IPAddress localIp = WiFi.localIP();
    LOGI("HMI UDP ACK TX type=%u seq=%u ack=%u flags=%u src=%u.%u.%u.%u:%u dst=%u.%u.%u.%u:%u begin=%u write=%u/%u end=%d sent=%u pending=%u",
         (unsigned)HmiUdpMsgType::Ack, (unsigned)ackSeq, (unsigned)seq, (unsigned)HMI_UDP_FLAG_IS_ACK,
         (unsigned)localIp[0], (unsigned)localIp[1], (unsigned)localIp[2], (unsigned)localIp[3], (unsigned)HMI_UDP_PORT,
         (unsigned)remoteIp_[0], (unsigned)remoteIp_[1], (unsigned)remoteIp_[2], (unsigned)remoteIp_[3], (unsigned)remotePort_,
         (unsigned)began, (unsigned)written, (unsigned)packetLen, ended, (unsigned)sent, (unsigned)reliable_.seq);
    return sent;
}

void HmiUdpServerModule::readUdp_(uint32_t nowMs)
{
    HmiUdpTransport::receive(udp_, buffers_->rx, sizeof(buffers_->rx), 4U,
        [&](const HmiUdpHeader& header, const uint8_t* payload) {
            if (!isValidInboundMessage_(header)) return;
            const IPAddress source = udp_.remoteIP();
            const auto type = static_cast<HmiUdpMsgType>(header.type);
            if (!HmiUdpTransport::peerAccepted(displayOnline_ && authenticatedRemoteIp_[0] != 0U,
                                               authenticatedRemoteIp_, source, type, HmiUdpMsgType::Hello)) return;
            remoteIp_ = source;
            remotePort_ = udp_.remotePort();
            handlePacket_(header, payload, nowMs);
        },
        [&](const uint8_t* data, size_t len) {
            if (len < sizeof(HmiUdpHeader)) return;
            const auto& candidate = *reinterpret_cast<const HmiUdpHeader*>(data);
            if (!HmiUdpTransport::isAck(candidate)) return;
            const IPAddress sourceIp = udp_.remoteIP();
            const IPAddress localIp = WiFi.localIP();
            LOGI("HMI UDP ACK RX invalid type=%u seq=%u ack=%u flags=%u src=%u.%u.%u.%u:%u dst=%u.%u.%u.%u:%u packetLen=%u pending=%u",
                 (unsigned)candidate.type, (unsigned)candidate.seq, (unsigned)candidate.ack, (unsigned)candidate.flags,
                 (unsigned)sourceIp[0], (unsigned)sourceIp[1], (unsigned)sourceIp[2], (unsigned)sourceIp[3], (unsigned)udp_.remotePort(),
                 (unsigned)localIp[0], (unsigned)localIp[1], (unsigned)localIp[2], (unsigned)localIp[3], (unsigned)HMI_UDP_PORT,
                 (unsigned)len, (unsigned)reliable_.seq);
        });
}

void HmiUdpServerModule::handlePacket_(const HmiUdpHeader& header, const uint8_t* payload, uint32_t nowMs)
{
    if (!isValidInboundMessage_(header)) return;
    const bool sessionWasOnline = displayOnline_;
    const bool inboundSequenceRestarted = hasLastRxSeq_ &&
        HmiUdpTransport::sequenceRestarted(header.seq, lastRxSeq_);
    lastRxSeq_ = header.seq;
    hasLastRxSeq_ = true;
    markRemote_(nowMs);

    const HmiUdpMsgType type = (HmiUdpMsgType)header.type;
    if (HmiUdpTransport::isAck(header)) {
        const bool matched = reliable_.matchesAck(header);
        const IPAddress sourceIp = udp_.remoteIP();
        const IPAddress localIp = WiFi.localIP();
        LOGI("HMI UDP ACK RX type=%u seq=%u ack=%u flags=%u src=%u.%u.%u.%u:%u dst=%u.%u.%u.%u:%u valid=1 pending=%u matched=%u",
             (unsigned)type, (unsigned)header.seq, (unsigned)header.ack, (unsigned)header.flags,
             (unsigned)sourceIp[0], (unsigned)sourceIp[1], (unsigned)sourceIp[2], (unsigned)sourceIp[3], (unsigned)udp_.remotePort(),
             (unsigned)localIp[0], (unsigned)localIp[1], (unsigned)localIp[2], (unsigned)localIp[3], (unsigned)HMI_UDP_PORT,
             (unsigned)reliable_.seq, (unsigned)matched);
        if (matched) {
            LOGD("HMI UDP reliable ACK type=%u seq=%u attempts=%u",
                 (unsigned)reliable_.type,
                 (unsigned)reliable_.seq,
                 (unsigned)reliable_.attempts);
            reliable_.clear();
        }
        return;
    }

    // HmiEvent is acknowledged only after it is safely queued (or recognized as
    // a replay). Otherwise a full application queue could make the sender drop
    // an action that Flow.io never accepted.
    // A Nextion identity is ACKed only after passing model and pairing
    // validation below. An ACK to an unknown/invalid model would cause
    // RemoteDisplay to stop retrying and leave the OTA selector at Unknown.
    if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U &&
        type != HmiUdpMsgType::HmiEvent &&
        type != HmiUdpMsgType::DisplayIdentity) {
        (void)sendAck_(header.seq);
    }

    switch (type) {
        case HmiUdpMsgType::FirmwareInfo: {
            // Metadata only; a sender cannot establish or redirect the OTA peer.
            if (!sessionWasOnline || authenticatedRemoteIp_[0] == 0U ||
                udp_.remoteIP() != authenticatedRemoteIp_ ||
                header.len != sizeof(HmiUdpFirmwareInfoPayload) || !payload) return;
            const auto* info = reinterpret_cast<const HmiUdpFirmwareInfoPayload*>(payload);
            if (!memchr(info->version, '\0', sizeof(info->version)) || !info->version[0]) return;
            // Keep the advertised version safe and bounded for display in JSON.
            for (size_t i = 0U; i < sizeof(info->version) && info->version[i]; ++i) {
                const char c = info->version[i];
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                      (c >= 'A' && c <= 'Z') || c == '.' || c == '-' ||
                      c == '+' || c == '_')) return;
            }
            hmiUdpCopyText(remoteFirmwareVersion_, sizeof(remoteFirmwareVersion_), info->version);
            remoteFirmwareDetected_ = true;
            return;
        }
        case HmiUdpMsgType::DisplayIdentity: {
            if (header.len != sizeof(HmiUdpDisplayIdentityPayload) || !payload
                || !displayOnline_ || authenticatedRemoteIp_[0] == 0U
                || udp_.remoteIP() != authenticatedRemoteIp_) return;
            const auto* report = reinterpret_cast<const HmiUdpDisplayIdentityPayload*>(payload);
            // Never trust unterminated or unknown model names when selecting a TFT.
            if (!memchr(report->model, '\0', sizeof(report->model)) ||
                !memchr(report->compatibility, '\0', sizeof(report->compatibility))) return;
            HmiDisplayIdentity identity{};
            if (!parseNextionDisplayModel(report->model, identity)
                || strcmp(identity.compatibility, report->compatibility) != 0) return;
            const bool supported =
                strcmp(identity.compatibility, "NX4832K035_011") == 0 ||
                strcmp(identity.compatibility, "NX8048P050_011") == 0 ||
                strcmp(identity.compatibility, "NX8048P070_011") == 0;
            if (!supported) return;
            identity.deviceFirmwareVersion = report->deviceFirmwareVersion;
            if (report->touchType <= static_cast<uint8_t>(HmiDisplayTouchType::Capacitive))
                identity.touchType = static_cast<HmiDisplayTouchType>(report->touchType);
            remoteDisplayIdentity_ = identity;
            remoteDisplayIdentityDetected_ = true;
            if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U) {
                (void)sendAck_(header.seq);
            }
            LOGI("HMI UDP remote Nextion identity=%s compatibility=%s", identity.model, identity.compatibility);
            return;
        }
        case HmiUdpMsgType::Hello: {
            if (header.len != sizeof(HmiUdpHelloPayload)) return;
            const auto* hello = reinterpret_cast<const HmiUdpHelloPayload*>(payload);
            HmiUdpWelcomePayload welcome{};
            welcome.flowFw = 1U;
            welcome.protoVersion = HMI_UDP_VERSION;
            welcome.accepted = tokenAccepted_(hello ? hello->tokenCrc : 0U) ? 1U : 0U;
            const IPAddress sourceIp = udp_.remoteIP();
            LOGI("HMI UDP Hello RX seq=%u ack=%u source=%u.%u.%u.%u:%u accepted=%u",
                 (unsigned)header.seq,
                 (unsigned)header.ack,
                 (unsigned)sourceIp[0],
                 (unsigned)sourceIp[1],
                 (unsigned)sourceIp[2],
                 (unsigned)sourceIp[3],
                 (unsigned)udp_.remotePort(),
                 (unsigned)welcome.accepted);
            if (welcome.accepted == 0U) {
                authenticatedRemoteIp_ = IPAddress();
                remoteFirmwareDetected_ = false;
                remoteFirmwareVersion_[0] = '\0';
                (void)sendPacket_(HmiUdpMsgType::Welcome, &welcome, sizeof(welcome));
                displayOnline_ = false;
                displaySleeping_ = false;
                displayVersionDetected_ = false;
                displayVersion_[0] = '\0';
                return;
            }
            // A different accepted remote requires a new physical identity.
            if (authenticatedRemoteIp_ != sourceIp) {
                remoteFirmwareDetected_ = false;
                remoteFirmwareVersion_[0] = '\0';
                remoteDisplayIdentity_ = HmiDisplayIdentity{};
                remoteDisplayIdentityDetected_ = false;
            }
            // A RemoteDisplay that has just restarted sends its first Hello
            // with ack=0. Clear any old model even when the sequence heuristic
            // misses a rapid same-IP reboot (e.g. seq=1 before and after).
            // Once it receives Welcome, the still-running process uses a
            // nonzero ACK and reannounces its this-boot UART-verified model.
            if (header.ack == 0U && remoteDisplayIdentityDetected_) {
                remoteDisplayIdentity_ = HmiDisplayIdentity{};
                remoteDisplayIdentityDetected_ = false;
                LOGI("HMI UDP remote Nextion identity cleared: fresh Hello without ACK");
            }
            // Only the accepted Hello establishes the peer's OTA HTTP address.
            // An arbitrary UDP packet must never redirect browser upgrades.
            authenticatedRemoteIp_ = sourceIp;
            const bool haveDisplayVersion = hello &&
                                            (hello->flags & HMI_UDP_HELLO_FLAG_NEXTION_VERSION_VALID) != 0U;
            const bool nextionSleeping = hello &&
                                         (hello->flags & HMI_UDP_HELLO_FLAG_NEXTION_SLEEPING) != 0U;
            const bool wasOnline = sessionWasOnline;
            const bool previousVersionDetected = displayVersionDetected_;
            char previousVersion[HMI_DISPLAY_VERSION_TEXT_MAX]{};
            strncpy(previousVersion, displayVersion_, sizeof(previousVersion) - 1U);
            previousVersion[sizeof(previousVersion) - 1U] = '\0';
            const bool newDisplayProcess = header.ack == 0U &&
                ((!wasOnline && !hasLastEventSeq_) || inboundSequenceRestarted);
            const bool freshDisplaySession = !wasOnline || newDisplayProcess;
            if (freshDisplaySession) {
                remoteFirmwareDetected_ = false;
                remoteFirmwareVersion_[0] = '\0';
                // Discard display-bound data from the old link. The full refresh
                // below rebuilds the screen from authoritative Flow.io state.
                clearReliableQueue_(true);
                LOGI("HMI UDP display link resynchronized");
            }
            if (newDisplayProcess) {
                // A fresh RemoteDisplay process has a new physical identity
                // verification lifetime. The previous model may be retained
                // as a UI hint remotely, but is no longer OTA authorization
                // until this boot reports a fresh UART-verified identity.
                remoteDisplayIdentity_ = HmiDisplayIdentity{};
                remoteDisplayIdentityDetected_ = false;
                ++remoteBootGeneration_;
                if (remoteBootGeneration_ == 0U) ++remoteBootGeneration_;
                LOGI("HMI UDP authenticated RemoteDisplay boot generation=%lu",
                     (unsigned long)remoteBootGeneration_);
                // A process restart resets the display sequence space. A mere
                // link outage does not: retain the deduplication window so an
                // event whose ACK was lost cannot execute twice after reconnect.
                HmiUdpTransport::clearQueue(eventHead_, eventTail_);
                hasLastEventSeq_ = false;
                lastEventSeq_ = 0U;
                LOGI("HMI UDP display process sequence window reset");
            }
            displayVersionDetected_ = haveDisplayVersion;
            if (haveDisplayVersion) {
                strncpy(displayVersion_, hello->nextionVersion, sizeof(displayVersion_) - 1U);
                displayVersion_[sizeof(displayVersion_) - 1U] = '\0';
            } else {
                displayVersion_[0] = '\0';
            }
            const bool versionChanged = previousVersionDetected != displayVersionDetected_ ||
                                        (displayVersionDetected_ && strcmp(previousVersion, displayVersion_) != 0);
            const bool displayVersionUpdated = !wasOnline || versionChanged;
            if (displayVersionUpdated) {
                displayVersionChangedPending_ = true;
            }
            const uint16_t fcdFw = hello ? hello->displayFw : 0U;
            const uint16_t fcdProto = hello ? hello->protoVersion : 0U;
            if (displayVersionUpdated) {
                if (displayVersionDetected_) {
                    LOGI("HMI UDP Flow Connect Display detected Nextion display version=%s fcd_fw=%u proto=%u",
                         displayVersion_,
                         (unsigned)fcdFw,
                         (unsigned)fcdProto);
                } else {
                    LOGI("HMI UDP Flow Connect Display detected Nextion display version unknown fcd_fw=%u proto=%u",
                         (unsigned)fcdFw,
                         (unsigned)fcdProto);
                }
            }
            displayOnline_ = true;
            displaySleeping_ = nextionSleeping;
            if (!nextionSleeping) {
                fullRefreshRequested_ = true;
                if (!wasOnline || freshDisplaySession) {
                    LOGI("HMI UDP Flow Connect Display fresh session detected");
                }
            }
            (void)sendPacket_(HmiUdpMsgType::Welcome, &welcome, sizeof(welcome));
            break;
        }
        case HmiUdpMsgType::Ping:
            (void)sendPacket_(HmiUdpMsgType::Pong, nullptr, 0U);
            break;
        case HmiUdpMsgType::FullRefresh:
            fullRefreshRequested_ = true;
            LOGD("HMI UDP full refresh requested by Flow Connect Display seq=%u", (unsigned)header.seq);
            break;
        case HmiUdpMsgType::HmiEvent: {
            if (header.len != sizeof(HmiUdpEventPayload) || !payload) return;
            if (hasLastEventSeq_ && HmiUdpTransport::sequenceReplay(header.seq, lastEventSeq_)) {
                LOGD("HMI UDP duplicate event ignored seq=%u", (unsigned)header.seq);
                if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U) (void)sendAck_(header.seq);
                return;
            }
            HmiEvent event{};
            hmiUdpPayloadToEvent(*reinterpret_cast<const HmiUdpEventPayload*>(payload), event);
            if (event.type == HmiEventType::DisplaySleep) {
                if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U) (void)sendAck_(header.seq);
                lastEventSeq_ = header.seq;
                hasLastEventSeq_ = true;
                displaySleeping_ = true;
                clearReliableQueue_(true);
                LOGI("HMI UDP display sleeping");
                return;
            }
            if (event.type == HmiEventType::DisplayWake) {
                if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U) (void)sendAck_(header.seq);
                lastEventSeq_ = header.seq;
                hasLastEventSeq_ = true;
                const bool wasSleeping = displaySleeping_;
                displaySleeping_ = false;
                fullRefreshRequested_ = true;
                LOGI("HMI UDP display awake%s", wasSleeping ? "" : " (already awake)");
                return;
            }
            if (pushEvent_(event)) {
                if ((header.flags & HMI_UDP_FLAG_ACK_REQUIRED) != 0U) (void)sendAck_(header.seq);
                lastEventSeq_ = header.seq;
                hasLastEventSeq_ = true;
                const bool menuEvent = hmiUdpIsMenuEvent(event.type);
                if (menuEvent) {
                    LOGI("HMI UDP menu event queued seq=%u type=%u row=%u value=%u",
                         (unsigned)header.seq,
                         (unsigned)event.type,
                         (unsigned)event.row,
                         (unsigned)event.value);
                } else {
                    if (event.type == HmiEventType::Command)
                        LOGI("HMI UDP touch command accepted seq=%u command=%u value=%u",
                             (unsigned)header.seq, (unsigned)event.command, (unsigned)event.value);
                    LOGD("HMI UDP event queued seq=%u type=%u command=%u value=%u row=%u",
                         (unsigned)header.seq,
                         (unsigned)event.type,
                         (unsigned)event.command,
                         (unsigned)event.value,
                         (unsigned)event.row);
                }
            } else {
                LOGW("HMI UDP event queue full seq=%u type=%u command=%u",
                     (unsigned)header.seq,
                     (unsigned)event.type,
                     (unsigned)event.command);
            }
            break;
        }
        case HmiUdpMsgType::RtcReadResponse: {
            if (header.len != sizeof(HmiUdpRtcPayload) || !payload) return;
            hmiUdpPayloadToRtc(*reinterpret_cast<const HmiUdpRtcPayload*>(payload), rtcResponse_);
            rtcResponseReady_ = true;
            LOGD("HMI UDP RTC response %u-%02u-%02u %02u:%02u:%02u",
                 (unsigned)rtcResponse_.year,
                 (unsigned)rtcResponse_.month,
                 (unsigned)rtcResponse_.day,
                 (unsigned)rtcResponse_.hour,
                 (unsigned)rtcResponse_.minute,
                 (unsigned)rtcResponse_.second);
            break;
        }
        default:
            break;
    }
}

void HmiUdpServerModule::markRemote_(uint32_t nowMs)
{
    if (!displayOnline_) {
        LOGI("HMI UDP display linked");
    }
    displayOnline_ = true;
    lastSeenMs_ = nowMs;
}

bool HmiUdpServerModule::isValidInboundMessage_(const HmiUdpHeader& header) const
{
    return hmiUdpValidInbound(header, HmiUdpReceiver::Server);
}

bool HmiUdpServerModule::pushEvent_(const HmiEvent& event)
{
    return HmiUdpTransport::push(eventQueue_, eventHead_, eventTail_, event);
}

bool HmiUdpServerModule::wifiConnected_() const
{
    if (dataStore_) return networkReady(*dataStore_);
    return wifiSvc_ && wifiSvc_->isConnected && wifiSvc_->isConnected(wifiSvc_->ctx);
}

bool HmiUdpServerModule::tokenAccepted_(uint32_t tokenCrc) const
{
    if (cfgData_.token[0] == '\0') return true;
    return tokenCrc != 0U && tokenCrc == hmiUdpTokenCrc(cfgData_.token);
}

void HmiUdpServerModule::fillConfigRowPayload_(HmiUdpConfigRowPayload& payload,
                                               uint8_t row,
                                               const ConfigMenuRowView& viewRow,
                                               ConfigMenuMode mode)
{
    payload = HmiUdpConfigRowPayload{};
    payload.row = row;
    payload.widget = (uint8_t)viewRow.widget;
    payload.editType = viewRow.editType;
    if (viewRow.visible) payload.flags |= HMI_UDP_CONFIG_ROW_VISIBLE;
    if (viewRow.valueVisible) payload.flags |= HMI_UDP_CONFIG_ROW_VALUE_VISIBLE;
    if (viewRow.editable) payload.flags |= HMI_UDP_CONFIG_ROW_EDITABLE;
    if (viewRow.dirty) payload.flags |= HMI_UDP_CONFIG_ROW_DIRTY;
    if (viewRow.canEnter) payload.flags |= HMI_UDP_CONFIG_ROW_CAN_ENTER;
    if (viewRow.canEdit) payload.flags |= HMI_UDP_CONFIG_ROW_CAN_EDIT;
    if (mode == ConfigMenuMode::Edit) payload.flags |= HMI_UDP_CONFIG_MODE_EDIT;
    hmiUdpCopyText(payload.label, sizeof(payload.label), viewRow.label);
    hmiUdpCopyText(payload.value, sizeof(payload.value), viewRow.value);
}
