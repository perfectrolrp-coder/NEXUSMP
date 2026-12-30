#include "engine/protocol.hpp"
#include "engine/legacy_reliability.hpp"
#include <array>
#include <chrono>
#include <iostream>
#include <random>
#include <unordered_map>

namespace engine {
namespace {
// Fixed wire substitution alphabet, not an authentication secret.
// Reference: public openmultiplayer/RakNet interface, SAMPRakNet.cpp.
// All state handling and validation below are independent NEXUS-MP code.
constexpr std::array<unsigned char, 256> wireAlphabet{
    0xb4, 0x62, 0x07, 0xe5, 0x9d, 0xaf, 0x63, 0xdd, 0xe3, 0xd0, 0xcc, 0xfe, 0xdc, 0xdb, 0x6b, 0x2e,
    0x6a, 0x40, 0xab, 0x47, 0xc9, 0xd1, 0x53, 0xd5, 0x20, 0x91, 0xa5, 0x0e, 0x4a, 0xdf, 0x18, 0x89,
    0xfd, 0x6f, 0x25, 0x12, 0xb7, 0x13, 0x77, 0x00, 0x65, 0x36, 0x6d, 0x49, 0xec, 0x57, 0x2a, 0xa9,
    0x11, 0x5f, 0xfa, 0x78, 0x95, 0xa4, 0xbd, 0x1e, 0xd9, 0x79, 0x44, 0xcd, 0xde, 0x81, 0xeb, 0x09,
    0x3e, 0xf6, 0xee, 0xda, 0x7f, 0xa3, 0x1a, 0xa7, 0x2d, 0xa6, 0xad, 0xc1, 0x46, 0x93, 0xd2, 0x1b,
    0x9c, 0xaa, 0xd7, 0x4e, 0x4b, 0x4d, 0x4c, 0xf3, 0xb8, 0x34, 0xc0, 0xca, 0x88, 0xf4, 0x94, 0xcb,
    0x04, 0x39, 0x30, 0x82, 0xd6, 0x73, 0xb0, 0xbf, 0x22, 0x01, 0x41, 0x6e, 0x48, 0x2c, 0xa8, 0x75,
    0xb1, 0x0a, 0xae, 0x9f, 0x27, 0x80, 0x10, 0xce, 0xf0, 0x29, 0x28, 0x85, 0x0d, 0x05, 0xf7, 0x35,
    0xbb, 0xbc, 0x15, 0x06, 0xf5, 0x60, 0x71, 0x03, 0x1f, 0xea, 0x5a, 0x33, 0x92, 0x8d, 0xe7, 0x90,
    0x5b, 0xe9, 0xcf, 0x9e, 0xd3, 0x5d, 0xed, 0x31, 0x1c, 0x0b, 0x52, 0x16, 0x51, 0x0f, 0x86, 0xc5,
    0x68, 0x9b, 0x21, 0x0c, 0x8b, 0x42, 0x87, 0xff, 0x4f, 0xbe, 0xc8, 0xe8, 0xc7, 0xd4, 0x7a, 0xe0,
    0x55, 0x2f, 0x8a, 0x8e, 0xba, 0x98, 0x37, 0xe4, 0xb2, 0x38, 0xa1, 0xb6, 0x32, 0x83, 0x3a, 0x7b,
    0x84, 0x3c, 0x61, 0xfb, 0x8c, 0x14, 0x3d, 0x43, 0x3b, 0x1d, 0xc3, 0xa2, 0x96, 0xb3, 0xf8, 0xc4,
    0xf2, 0x26, 0x2b, 0xd8, 0x7c, 0xfc, 0x23, 0x24, 0x66, 0xef, 0x69, 0x64, 0x50, 0x54, 0x59, 0xf1,
    0xa0, 0x74, 0xac, 0xc6, 0x7d, 0xb5, 0xe6, 0xe2, 0xc2, 0x7e, 0x67, 0x17, 0x5e, 0xe1, 0xb9, 0x3f,
    0x6c, 0x70, 0x08, 0x99, 0x45, 0x56, 0x76, 0xf9, 0x9a, 0x97, 0x19, 0x72, 0x5c, 0x02, 0x8f, 0x58,
};
constexpr auto lifetime=std::chrono::seconds(10);
constexpr std::size_t maxPending=128;
constexpr unsigned cookieMask=0x6969;
constexpr unsigned openRequest=0x18, openReply=0x19, openCookie=0x1a;
static unsigned byte(char c){return static_cast<unsigned char>(c);}
static std::string twoByteValue(unsigned id,unsigned value){
    return {static_cast<char>(id),static_cast<char>(value&255),static_cast<char>(value>>8)};
}
class LegacyHandshake final:public Protocol {
    struct Opening {
        unsigned cookie;
        Clock::time_point deadline;
        bool verified=false,observed=false,parsed=false,acked=false,requestSeen=false,rejected=false;
    };
    std::unordered_map<Peer,Opening,PeerHash> pending_;
    std::mt19937 random_{std::random_device{}()};
    const unsigned portMask_;
    std::string decode(std::string_view input) const {
        if(input.size()<2||input.size()>1232)return {};
        std::string body;
        body.reserve(input.size()-1);
        unsigned parity=0;
        for(std::size_t i=0;i+1<input.size();++i){
            unsigned index=byte(input[i+1]);
            if(i%2!=0)index^=portMask_;
            unsigned value=wireAlphabet[index];
            body.push_back(static_cast<char>(value));
            parity^=value&0xaa;
        }
        if(parity!=byte(input.front()))return {};
        return body;
    }
    unsigned newCookie(){
        // Exclude initial sentinel values and previously active challenge values.
        std::uniform_int_distribution<unsigned> pick(1,65535);
        for(;;){
            auto value=pick(random_);
            if(value==cookieMask)continue;
            bool used=false;
            for(const auto& entry:pending_)if(entry.second.cookie==value){used=true;break;}
            if(!used)return value;
        }
    }
public:
    explicit LegacyHandshake(std::uint16_t port):portMask_((port&255)^0xcc){}
    const char* name()const override{return "legacy-udp-ack-experimental";}
    bool accepts(std::string_view input)const override{return input.size()>=2;}
    void tick(Clock::time_point now)override{
        std::erase_if(pending_,[&](const auto& entry){return now>=entry.second.deadline;});
    }
    std::string handle(Peer peer,std::string_view input,Clock::time_point now)override{
        auto body=decode(input);
        if(body.empty())return {};
        auto it=pending_.find(peer);
        if(it!=pending_.end()&&now>=it->second.deadline){
            pending_.erase(it);it=pending_.end();
        }
        if(body.size()==3&&byte(body[0])==openRequest){
            unsigned response=byte(body[1])|(byte(body[2])<<8);
            if(it==pending_.end()){
                if(response!=0&&response!=cookieMask)return {};
                if(pending_.size()>=maxPending)return {};
                auto inserted=pending_.emplace(peer,Opening{newCookie(),now+lifetime});
                it=inserted.first;
                std::cout<<"[legacy] Opening cookie issued.\n";
            }
            auto& state=it->second;
            if(response==(state.cookie^cookieMask)){
                if(!state.verified){
                    state.verified=true;
                    std::cout<<"[legacy] Opening cookie verified; UDP reply prepared (not authenticated).\n";
                }
                return {static_cast<char>(openReply),0};
            }
            if(response==0||response==cookieMask)return twoByteValue(openCookie,state.cookie);
            return {};
        }
        if(it==pending_.end()||!it->second.verified)return {};
        auto& state=it->second;
        if(!state.observed){
            state.observed=true;
            std::cout<<"[legacy] Post-open datagram observed ("<<body.size()<<" bytes).\n";
        }
        auto datagram=legacy::parseDatagram(body);
        if(!datagram){
            if(!state.rejected){
                state.rejected=true;
                std::cout<<"[legacy] Unsupported or malformed transport frame; no ACK.\n";
            }
            return {};
        }
        if(!state.parsed&&!datagram->frames.empty()){
            state.parsed=true;
            std::cout<<"[legacy] Transport decoded: "<<datagram->frames.size()
                     <<" frame(s); first sequence="<<datagram->frames.front().sequence
                     <<", reliability="<<unsigned(datagram->frames.front().reliability)
                     <<", payload bits="<<datagram->frames.front().payloadBits<<".\n";
        }
        for(const auto& frame:datagram->frames){
            if(frame.messageType==0x0b&&!state.requestSeen){
                state.requestSeen=true;
                std::cout<<"[legacy] Client connection request identified; authentication pending.\n";
            }
        }
        auto ack=legacy::makeAcknowledgements(*datagram);
        if(!ack.empty()&&!state.acked){
            state.acked=true;
            std::cout<<"[legacy] Reliable transport ACK prepared; no authenticated session.\n";
        }
        // ACKs confirm receipt only. No World player, callbacks, RPCs, or authentication.
        return ack;
    }
};
}
std::unique_ptr<Protocol> makeLegacyHandshake(std::uint16_t port){
    return std::make_unique<LegacyHandshake>(port);
}
}
