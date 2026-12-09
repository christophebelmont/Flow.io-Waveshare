// Native test of the production TFT upload primitives, with a deterministic UART.
#include "NextionTftUpload.h"
#include "OtaSha256.h"
#include <algorithm>
#include <cassert>
#include <deque>
#include <string>
#include <vector>
using namespace NextionTftUpload;
static uint32_t clockMs;
uint32_t millis() { return clockMs; }
void delay(uint32_t ms) { clockMs += ms; }
struct Panel {
    size_t size = 0, received = 0, ackCount = 0, missingAck = 0;
    uint32_t baud = 115200, commandBaud = 115200;
    bool armed = false, handshake = false, ready = true, failWrite = false, failCommand = false;
    std::vector<uint32_t> commands;
    std::deque<int> input;
    void set(uint32_t rate) {
        baud = rate;
        if (armed && rate == UploadBaud) { input.push_back(0x05); armed = false; handshake = true; }
        if (rate == 115200 && received == size && size && ready && ackCount == (size+4095)/4096) {
            input.insert(input.end(), {0x88, 0xff, 0x01, 0x88, 0xff, 0xff, 0xff});
        }
    }
    bool send(const char* cmd) {
        if (std::string(cmd).find("whmi-wri ") != 0) return true;
        commands.push_back(baud);
        if (failCommand) return false;
        assert(std::string(cmd) == "whmi-wri "+std::to_string(size)+",460800,0");
        armed = baud == commandBaud;
        return true;
    }
    int available() { return int(input.size()); }
    int read() { auto v=input.front(); input.pop_front(); return v; }
    void flush() {}
    size_t write(const uint8_t* data, size_t n) {
        assert(handshake && baud == UploadBaud);
        assert(n && n <= PacketSize - received % PacketSize && received+n <= size);
        assert(input.empty()); // Never send data before consuming the previous ACK.
        if (failWrite) return n-1;
        for (size_t i=0;i<n;++i) assert(data[i] == uint8_t((received+i)%251));
        received += n;
        if (received % PacketSize == 0 || received == size) {
            ++ackCount;
            if (ackCount != missingAck) input.push_back(0x05);
        }
        return n;
    }
};
// Emulate the suspended local UART, including baud discovery and preflight.
using String = std::string;
static constexpr int SERIAL_8N1 = 0;
struct LocalSerial : Panel {
    std::string command;
    unsigned terminators = 0;
    bool ended = false;
    void begin(uint32_t rate, int, int, int) { set(rate); }
    void updateBaudRate(uint32_t rate) { set(rate); }
    void end() { ended = true; }
    void print(const char* text) { command = text; terminators = 0; }
    using Panel::write;
    size_t write(uint8_t byte) {
        assert(byte == 0xff);
        if (++terminators != 3) return 1;
        if (command == "connect" && baud == commandBaud) {
            const std::string reply = "comok mock";
            input.insert(input.end(), reply.begin(), reply.end());
            input.insert(input.end(), {0xff, 0xff, 0xff});
        } else if (command.find("print \"") == 0 && baud == commandBaud) {
            const auto value = command.substr(7, command.size()-8);
            input.insert(input.end(), value.begin(), value.end());
        } else if ((command == "get sleep" || command == "get dim") && baud == commandBaud) {
            input.insert(input.end(), {0x71, 1, 0, 0, 0, 0xff, 0xff, 0xff});
        } else {
            assert(send(command.c_str()));
        }
        return 1;
    }
};
static LocalSerial Serial2;
#include "NextionLocalUpload.h"

static StartResult begin(Panel& p, uint32_t& last) {
    return start(p,p.size,115200,[&](uint32_t b){p.set(b);},
                 [&](const char* s){return p.send(s);},last);
}
static FinishResult complete(Panel& p,size_t pending) {
    return finish(p,pending,115200,[&](uint32_t b){p.set(b);});
}
static std::vector<uint8_t> image(size_t size) {
    std::vector<uint8_t> data(size);
    for(size_t i=0;i<size;++i) data[i]=uint8_t(i%251);
    return data;
}
int main() {
    size_t cases=0;
    // Cover local streaming chunks and RemoteDisplay 4096-byte reads, including
    // exact block boundaries, partial tails and realistic multi-megabyte images.
    for(size_t size : {size_t(1),size_t(4095),size_t(4096),size_t(4097),size_t(8192),size_t(8193),size_t(1233260),size_t(1854492),size_t(3596796),size_t(3766920),size_t(4160064),size_t(1883856),size_t(2089200),size_t(6*1024*1024)}) {
        for (size_t chunk : {size_t(257),size_t(4096),size_t(65536)}) {
            for (uint32_t command : {115200U,9600U}) {
                Panel p; p.size=size; p.commandBaud=command; uint32_t last=0; clockMs=0;
                assert(begin(p,last)==StartResult::Ok && last==command);
                assert(p.commands.size()==(command==9600?2U:1U));
                size_t pending=0; auto data=image(size);
                for(size_t off=0;off<size;) {
                    size_t n=std::min(chunk,size-off);
                    assert(transfer(p,data.data()+off,n,pending)==TransferResult::Ok);
                    off+=n;
                    // RemoteDisplay ACKs before requesting its next 4096-byte read.
                    if (chunk==PacketSize && off<size) {
                        assert(acknowledgePacket(p));
                        pending=0;
                    }
                }
                assert(complete(p,pending)==FinishResult::Ok);
                assert(p.received==size && p.ackCount==(size+4095)/4096 && p.baud==115200);
                ++cases;
            }
        }
    }
    for (int mode=0;mode<7;++mode) {
        Panel p; p.size=8193; clockMs=0; uint32_t last=0; size_t pending=0; auto data=image(p.size);
        if(mode==0) p.commandBaud=19200;
        if(mode==1) p.failCommand=true;
        if(mode==2) p.missingAck=1;
        if(mode==3) p.missingAck=3;
        if(mode==4) p.ready=false;
        if(mode==5) p.failWrite=true;
        if(mode==6) p.size=0;
        auto started=begin(p,last);
        if(mode==0) {assert(started==StartResult::AckTimeout && p.received==0 && p.baud==115200); assert(clockMs>=4000);}
        else if(mode==1 || mode==6) {assert(started==StartResult::CommandFailed && p.received==0);}
        else {
            assert(started==StartResult::Ok);
            auto result=transfer(p,data.data(),p.size,pending);
            if(mode==2) {assert(result==TransferResult::AckTimeout && p.received==4096);}
            else if(mode==5) {assert(result==TransferResult::WriteFailed && p.received==0);}
            else {
                assert(result==TransferResult::Ok);
                auto finished=complete(p,pending);
                assert(finished==(mode==3?FinishResult::AckTimeout:FinishResult::ReadyTimeout));
                assert(p.baud==115200);
            }
        }
        ++cases;
    }
    // Exercise the transaction used by BOTH production adapters, including
    // streamed ACKs, fragmented PSRAM chunks, and repeated updates.
    size_t sessionCases=0;
    Session session;
    for (size_t size : {size_t(4096), size_t(4097), size_t(3596796), size_t(3766920)}) {
        for (bool streaming : {false,true}) {
            Panel panel; panel.size=size; uint32_t last=0;
            auto data=image(size);
            auto set=[&](uint32_t b){panel.set(b);};
            auto send=[&](const char* c){return panel.send(c);};
            assert(session.begin(panel,size,115200,set,send,last));
            for(size_t offset=0;offset<size;) {
                const size_t count=std::min(streaming ? size_t(4096) : size_t(257), size-offset);
                assert(session.write(panel,data.data()+offset,count));
                offset+=count;
                if(streaming && offset<size) assert(session.acknowledgeIntermediate(panel));
            }
            assert(session.complete(panel,115200,set));
            assert(panel.received==size && panel.baud==115200);
            assert(!session.write(panel,data.data(),1));
            ++sessionCases;
        }
    }
    for (int mode=0;mode<8;++mode) {
        Panel panel; panel.size=8193; uint32_t last=0; auto data=image(panel.size);
        auto set=[&](uint32_t b){panel.set(b);};
        auto send=[&](const char* c){return panel.send(c);};
        session.reset();
        if(mode==0) {assert(!session.write(panel,data.data(),1)); assert(panel.received==0);}
        else {
            if(mode==1) panel.commandBaud=19200;
            if(mode==2) panel.missingAck=1;
            if(mode==3) panel.missingAck=3;
            if(mode==4) panel.ready=false;
            if(mode==5) panel.failWrite=true;
            const bool begun=session.begin(panel,panel.size,115200,set,send,last);
            if(mode==1) {assert(!begun && session.failure()==Failure::InitialAck && panel.received==0);}
            else {
                assert(begun);
                if(mode==6) {assert(!session.write(panel,data.data(),data.size()+1)); assert(panel.received==0);}
                else if(mode==7) {assert(session.write(panel,data.data(),4096)); assert(!session.complete(panel,115200,set));}
                else {
                    const bool written=session.write(panel,data.data(),data.size());
                    if(mode==2) {assert(!written && session.failure()==Failure::PacketAck && panel.received==4096);}
                    else if(mode==5) {assert(!written && session.failure()==Failure::Write);}
                    else {assert(written); assert(!session.complete(panel,115200,set));
                        assert(session.failure()==(mode==3?Failure::FinalAck:Failure::Ready));}
                }
            }
            assert(session.failure()!=Failure::None && diagnostic(session.failure()));
        }
        ++sessionCases;
    }
    // The real local adapter must discover the panel at either command rate,
    // upload at the common 460800 rate, and listen for ready at normal 115200.
    for (uint32_t commandRate : {115200U, 9600U}) {
        Serial2 = LocalSerial{};
        Serial2.size = 8193;
        Serial2.commandBaud = commandRate;
        NextionLocalUpload local(115200U, 44, 43);
        auto data = image(Serial2.size);
        assert(local.prepareUpload(uint32_t(data.size())));
        assert(Serial2.baud == UploadBaud);
        for (size_t off = 0; off < data.size();) {
            const size_t count = std::min(size_t(1024), data.size()-off);
            assert(local.upload(data.data()+off,count));
            off += count;
        }
        assert(local.finishUpload());
        assert(Serial2.baud == 115200 && Serial2.received == data.size());
        local.end(true);
        assert(Serial2.ended);
    }
    std::printf("PASS: real local adapter, normal and recovery command baud, common TFT speed and normal restore\n");
    uint8_t expected[OtaSha256::DigestSize]{}, actual[OtaSha256::DigestSize]{};
    std::string lower(64,'a'), upper(64,'A');
    assert(OtaSha256::parse(lower.c_str(),expected,false));
    assert(OtaSha256::parse(upper.c_str(),actual));
    assert(OtaSha256::matches(actual,expected));
    assert(!OtaSha256::parse(upper.c_str(),actual,false));
    assert(!OtaSha256::parse("abc",actual));
    lower[63]='g'; assert(!OtaSha256::parse(lower.c_str(),actual));
    actual[31]^=1; assert(!OtaSha256::matches(actual,expected));
    std::printf("PASS: %zu shared TFT session scenarios, repeated updates and SHA-256 validation\n",sessionCases);
    std::printf("PASS: %zu native UART TFT update scenarios (84 success + 7 failures)\n",cases);
}
