#include "shared/hmi/HmiUdpTransport.h"
#include <cassert>
#include <cstdio>
#include <deque>
#include <vector>
#include <array>

using namespace HmiUdpTransport;
struct Datagram {
    std::vector<uint8_t> bytes;
};
struct FakeUdp {
    std::deque<Datagram> incoming;
    bool buffered = false, beginOk = true;
    bool shortWrite = false;
    int endResult = 1;
    unsigned begins = 0, ends = 0;
    int beginPacket(int, uint16_t) { ++begins; return beginOk; }
    size_t write(const uint8_t*, size_t len) { return shortWrite ? len - 1 : len; }
    int endPacket() { ++ends; return endResult; }
    int parsePacket() {
        if (buffered || incoming.empty()) return 0;
        buffered = true;
        return static_cast<int>(incoming.front().bytes.size());
    }
    int read(uint8_t* buffer, size_t capacity) {
        assert(buffered);
        auto& bytes = incoming.front().bytes;
        size_t count = bytes.size() < capacity ? bytes.size() : capacity;
        memcpy(buffer, bytes.data(), count);
        incoming.pop_front(); buffered = false;
        return static_cast<int>(count);
    }
    int available() { return buffered ? static_cast<int>(incoming.front().bytes.size()) : 0; }
    int read() {
        assert(buffered);
        auto& bytes = incoming.front().bytes;
        const int value = bytes.front();
        bytes.erase(bytes.begin());
        if (bytes.empty()) { incoming.pop_front(); buffered = false; }
        return value;
    }
};
int main() {
    // Every sequence at the uint16 rollover with empty, same, next and old.
    for (unsigned i=0; i<65536; ++i) {
        const uint16_t n = static_cast<uint16_t>(i);
        assert(sequenceReplay(n,n));
        assert(!sequenceReplay(static_cast<uint16_t>(n+1),n));
        assert(sequenceReplay(static_cast<uint16_t>(n-1),n));
        assert(sequenceRestarted(static_cast<uint16_t>(n+32768),n));
    }
    constexpr uint32_t delays[] = {150,150,300,600,1200,2000};
    for (unsigned i=0;i<256;++i) assert(retryDelay(i)==delays[i<5?i:5]);
    assert(!elapsed(0x10U,0xfffffff0U,33U));
    assert(elapsed(0x10U,0xfffffff0U,32U));
    uint8_t buffer[HMI_UDP_MAX_PACKET]{};
    uint16_t seq=65535;
    HmiUdpEventPayload event{};
    ReliableState state;
    assert(state.prepare(buffer,sizeof(buffer),HmiUdpMsgType::HmiEvent,seq,123,&event,sizeof(event)));
    assert(state.seq==65535 && seq==0 && state.due(1));
    const auto original = std::vector<uint8_t>(buffer,buffer+state.len);
    for (unsigned i=0;i<300;++i) {
        uint32_t now=state.lastSendMs+retryDelay(state.attempts);
        assert(state.due(now));
        state.sent(now);
        assert(!state.due(now+retryDelay(state.attempts)-1));
        assert(std::vector<uint8_t>(buffer,buffer+state.len)==original);
    }
    assert(state.attempts==255);
    HmiUdpHeader ack{};
    ack.type=static_cast<uint8_t>(HmiUdpMsgType::Ack); ack.ack=0;
    assert(!state.matchesAck(ack));
    ack.ack=65535; assert(state.matchesAck(ack));
    state.resetSession(true); assert(state.len && state.seq==65535);
    state.resetSession(false); assert(!state.len);
    assert(state.prepare(buffer,sizeof(buffer),HmiUdpMsgType::RtcReadResponse,seq,4,&event,1));
    assert(state.seq==0);
    state.resetSession(true); assert(!state.len);
    assert(!state.prepare(buffer,sizeof(buffer),HmiUdpMsgType::HmiEvent,seq,0,nullptr,1));

    struct Message { HmiUdpMsgType type; size_t size; bool server; bool client; };
    const Message messages[]={
        {HmiUdpMsgType::Hello,sizeof(HmiUdpHelloPayload),true,false},
        {HmiUdpMsgType::Welcome,sizeof(HmiUdpWelcomePayload),false,true},
        {HmiUdpMsgType::DisplayIdentity,sizeof(HmiUdpDisplayIdentityPayload),true,false},
        {HmiUdpMsgType::FirmwareInfo,sizeof(HmiUdpFirmwareInfoPayload),true,false},
        {HmiUdpMsgType::HmiEvent,sizeof(HmiUdpEventPayload),true,false},
        {HmiUdpMsgType::RtcReadResponse,sizeof(HmiUdpRtcPayload),true,false},
        {HmiUdpMsgType::Ping,0,true,false},{HmiUdpMsgType::Pong,0,true,true},
        {HmiUdpMsgType::Ack,0,true,true},{HmiUdpMsgType::FullRefresh,0,true,true},
        {HmiUdpMsgType::RtcReadRequest,0,false,true},
        {HmiUdpMsgType::RtcWrite,sizeof(HmiUdpRtcPayload),false,true},
        {HmiUdpMsgType::HomeText,sizeof(HmiUdpHomeTextPayload),false,true},
        {HmiUdpMsgType::HomeGauge,sizeof(HmiUdpHomeGaugePayload),false,true},
        {HmiUdpMsgType::HomeV2Needles,sizeof(HmiUdpHomeV2NeedlesPayload),false,true},
        {HmiUdpMsgType::HomeStateBits,sizeof(HmiUdpStateBitsPayload),false,true},
        {HmiUdpMsgType::HomeAlarmBits,sizeof(HmiUdpAlarmBitsPayload),false,true},
        {HmiUdpMsgType::SleepTimeout,sizeof(HmiUdpSleepTimeoutPayload),false,true},
        {HmiUdpMsgType::ConfigStart,sizeof(HmiUdpConfigStartPayload),false,true},
        {HmiUdpMsgType::ConfigRow,sizeof(HmiUdpConfigRowPayload),false,true},
        {HmiUdpMsgType::ConfigEnd,sizeof(HmiUdpConfigEndPayload),false,true},
        {HmiUdpMsgType::ConfigViewSnapshot,sizeof(HmiUdpConfigViewSnapshotPayload),false,true},
    };
    for (const auto& m:messages) {
        HmiUdpHeader h{}; h.type=static_cast<uint8_t>(m.type);
        for (size_t length=0;length<512;++length) {
            h.len=length;
            assert(hmiUdpValidInbound(h,HmiUdpReceiver::Server)==(length==m.size && m.server));
            assert(hmiUdpValidInbound(h,HmiUdpReceiver::Client)==(length==m.size && m.client));
        }
        h.len=m.size;h.flags=HMI_UDP_FLAG_IS_ACK;
        assert(hmiUdpValidInbound(h,HmiUdpReceiver::Server)==(m.type==HmiUdpMsgType::Ack));
        assert(hmiUdpValidInbound(h,HmiUdpReceiver::Client)==(m.type==HmiUdpMsgType::Ack));
    }
    assert(peerAccepted(false,1,2,HmiUdpMsgType::Hello,HmiUdpMsgType::Hello));
    assert(!peerAccepted(false,1,2,HmiUdpMsgType::Ack,HmiUdpMsgType::Hello));
    assert(!peerAccepted(true,1,2,HmiUdpMsgType::Hello,HmiUdpMsgType::Hello));
    assert(!peerAccepted(true,1,2,HmiUdpMsgType::Ack,HmiUdpMsgType::Hello));
    assert(peerAccepted(true,1,1,HmiUdpMsgType::Ack,HmiUdpMsgType::Hello));
    assert(peerAccepted(false,1,2,HmiUdpMsgType::Welcome,HmiUdpMsgType::Welcome));
    assert(!peerAccepted(false,1,2,HmiUdpMsgType::HomeText,HmiUdpMsgType::Welcome));
    int ring[6]{}; uint8_t head=0,tail=0; int item=0;
    for (int cycle=0;cycle<100;++cycle) {
        for(int i=1;i<=5;++i) assert(push(ring,head,tail,i));
        assert(!push(ring,head,tail,6));
        for(int i=1;i<=5;++i) { assert(dequeue(ring,head,tail,item)); assert(item==i); }
        assert(!dequeue(ring,head,tail,item));
    }
    {
        // A calibration reference typed on a remote screen crosses UDP unchanged.
        HmiEvent sent{}, received{};
        sent.type = HmiEventType::Command;
        sent.command = HmiCommandId::CalibrationRequest;
        sent.value = 0x20;
        snprintf(sent.text, sizeof(sent.text), "-1234,56");
        HmiUdpEventPayload payload{};
        hmiUdpEventToPayload(sent, payload);
        hmiUdpPayloadToEvent(payload, received);
        assert(received.type == sent.type && received.command == sent.command && received.value == 0x20);
        assert(strcmp(received.text, "-1234,56") == 0);
    }
    FakeUdp udp;
    size_t length=0;
    assert(buildAck(buffer,sizeof(buffer),length,1,123));
    assert(send(udp,1,42110,buffer,length).ok(length));
    udp.shortWrite=true;
    assert(!send(udp,1,42110,buffer,length).ok(length)); assert(udp.ends==2);
    udp.shortWrite=false; udp.beginOk=false;
    assert(!send(udp,1,42110,buffer,length).ok(length)); assert(udp.ends==2);
    udp.beginOk=true;udp.endResult=0;
    assert(!send(udp,1,42110,buffer,length).ok(length));
    auto good=Datagram{std::vector<uint8_t>(buffer,buffer+length)};
    auto bad=good; bad.bytes.back()^=0x80U;
    udp.incoming={good,bad,Datagram{std::vector<uint8_t>(600,0xaa)},good,good,good,good,good,good};
    int valid=0,invalid=0;
    auto v=[&](const HmiUdpHeader& h,const uint8_t*){assert(h.ack==123);++valid;};
    auto iv=[&](const uint8_t*,size_t){++invalid;};
    receive(udp,buffer,sizeof(buffer),4,v,iv);
    assert(valid==2 && invalid==1 && !udp.buffered && udp.incoming.size()==5);
    receive(udp,buffer,sizeof(buffer),8,v,iv);
    assert(valid==7 && invalid==1 && udp.incoming.empty() && !udp.buffered);
    puts("PASS UDP v7: 262144 sequence cases, 22528 direction/length checks, retry saturation, queues, peer filtering, partial TX and bounded RX");
}
