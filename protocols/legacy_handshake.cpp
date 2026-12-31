#include "engine/protocol.hpp"
#include "engine/legacy_reliability.hpp"
#include "engine/legacy_auth.hpp"
#include "engine/legacy_rpc.hpp"
#include <array>
#include <bitset>
#include <algorithm>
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
constexpr unsigned connectionRequest=0x0b, authKey=0x0c, connectionAccepted=0x22, newIncoming=0x1e, rpc=0x14, disconnect=0x20;
constexpr unsigned maxTransmissions=4;
static unsigned byte(char c){return static_cast<unsigned char>(c);}
static std::string twoByteValue(unsigned id,unsigned value){
    return {static_cast<char>(id),static_cast<char>(value&255),static_cast<char>(value>>8)};
}
class LegacyHandshake final:public Protocol {
    enum class TxPurpose { Challenge, Acceptance, InitGame, ClassPreview, SpawnDecision, ClientMessage };
    struct Transmission {
        std::uint16_t sequence;
        std::string wire;
        Clock::time_point due;
        unsigned attempts=0;
        TxPurpose purpose;
    };
    struct Opening {
        unsigned cookie;
        Clock::time_point deadline;
        bool verified=false,observed=false,parsed=false,acked=false,requestSeen=false,rejected=false;
        bool challengeSent=false,proofVerified=false,failed=false,acceptedSent=false,arrivalSeen=false;
        std::string challenge;
        std::optional<Transmission> tx;
        std::optional<std::uint16_t> transportIndex;
        std::uint16_t nextSequence=0;
        std::uint32_t joinToken=0;
        bool joinRejected=false;
        std::optional<legacy::JoinRequest> joinRequest;
        std::uint64_t playerGeneration=0;
        bool initSent=false,initConfirmed=false;
        std::uint16_t nextRpcOrder=0;
        // Bounded reliable application replay ledger, shared by RPC 128/129/52.
        std::vector<std::uint16_t> rpcSequences;
        std::optional<std::uint32_t> deferredClass;
        unsigned diagnosticFrames=0;
        std::optional<legacy::SpawnPoint> selectedClass;
        bool spawnAuthorized=false,spawnGrantSent=false,spawnCompleted=false;
        std::optional<std::uint16_t> lastFootSequence;
        // Live sequence window across on-foot and text traffic. Unlike the
        // finite handshake ledger, it advances for long-running sessions.
        std::optional<std::uint16_t> liveHighest;
        std::bitset<256> liveSeen;
        Clock::time_point chatWindow{};
        unsigned chatCount=0;
        unsigned lastMessageSerial=0;
        std::string messageRemainder;
        unsigned remainderColor=0xffffffffu;
    };
    std::unordered_map<Peer,Opening,PeerHash> pending_;
    std::mt19937 random_{std::random_device{}()};
    const unsigned portMask_;
    const bool authEnabled_,joinEnabled_,initEnabled_,spawnEnabled_;
    const std::string hostname_;
    const unsigned tickRate_;
    const std::chrono::seconds activeLifetime_;
    World& world_;
    void dropPlayer(Peer peer,const Opening& state,const char* reason){
        if(!state.playerGeneration)return;
        auto* p=world_.get(peer);
        if(p&&p->generation==state.playerGeneration)world_.leave(peer,reason);
    }
    Player* currentPlayer(Peer peer,const Opening& state){
        if(!state.playerGeneration)return nullptr;
        auto* p=world_.get(peer);
        return p&&p->generation==state.playerGeneration?p:nullptr;
    }
    void progress(Peer peer,Opening& state,Clock::time_point now){
        if(auto* p=currentPlayer(peer,state)){
            p->seen=now;
            state.deadline=now+(state.spawnCompleted?activeLifetime_:lifetime);
        }
    }
    void failLocal(Peer peer,Opening& state,const char* reason){
        dropPlayer(peer,state,reason);
        state.playerGeneration=0;
        state.failed=true;state.tx.reset();state.deferredClass.reset();
    }
    bool queueRpc(Opening& state,legacy::RpcWire packet,TxPurpose purpose,Clock::time_point now){
        if(state.tx)return false;
        auto wire=legacy::makeReliableOrderedFrame(state.nextSequence,packet.bytes,packet.bits,2,state.nextRpcOrder);
        if(wire.empty())return false;
        auto seq=state.nextSequence++;
        ++state.nextRpcOrder;
        state.tx=Transmission{seq,std::move(wire),now,0,purpose};
        return true;
    }
    void preview(Peer peer,Opening& state,std::uint32_t index,Clock::time_point now){
        auto* p=currentPlayer(peer,state);
        if(!p||!queueRpc(state,legacy::makeClassPreview(index,p->game),TxPurpose::ClassPreview,now)){
            failLocal(peer,state,"timeout");return;
        }
        state.selectedClass=legacy::classSpawnPoint(index,p->game);
        progress(peer,state,now);
        std::cout<<"[legacy] RPC 128 class preview queued; requested index="<<index<<". No spawn authorization.\n";
    }
    void confirmInit(Peer peer,Opening& state,Clock::time_point now,bool ack){
        if(state.initConfirmed)return;
        state.initConfirmed=true;
        progress(peer,state,now);
        if(ack)std::cout<<"[legacy] RPC 139 InitGame transport ACK confirmed (not graphical readiness).\n";
        else std::cout<<"[legacy] RPC 139 InitGame progress inferred from class request; no explicit ACK.\n";
    }
    bool rememberRpc(Opening& state,std::uint16_t sequence){
        const auto limit=spawnEnabled_?64u:32u;
        if(state.rpcSequences.size()>=limit||
           std::find(state.rpcSequences.begin(),state.rpcSequences.end(),sequence)!=state.rpcSequences.end())return false;
        state.rpcSequences.push_back(sequence);
        return true;
    }
    void receiveClass(Peer peer,Opening& state,const legacy::Frame& frame,Clock::time_point now){
        if(!initEnabled_||state.failed||!state.initSent||!currentPlayer(peer,state))return;
        auto index=legacy::parseClassRequest(frame);
        if(!index)return;
        // One bounded class-preview pipeline. Reliable duplicate frames never
        // reapply class selection or replace the current retransmission.
        if(state.spawnAuthorized||state.spawnCompleted)return;
        if(state.tx&&state.tx->purpose!=TxPurpose::InitGame&&state.tx->purpose!=TxPurpose::ClassPreview)return;
        if(state.tx&&state.tx->purpose==TxPurpose::ClassPreview&&state.deferredClass)return;
        if(!rememberRpc(state,frame.sequence))return;
        if(state.tx&&state.tx->purpose==TxPurpose::InitGame){
            state.tx.reset(); // Application progress indicates receipt of InitGame.
            confirmInit(peer,state,now,false);
        }
        if(!state.initConfirmed)return;
        if(state.tx){state.deferredClass=*index;return;}
        preview(peer,state,*index,now);
    }
    void receiveSpawnRequest(Peer peer,Opening& state,const legacy::Frame& frame,Clock::time_point now){
        if(!spawnEnabled_||state.failed||!legacy::parseEmptyRpc(frame,129)||
           !rememberRpc(state,frame.sequence)||!state.initConfirmed||
           state.spawnAuthorized||state.spawnCompleted||state.deferredClass)return;
        auto* p=currentPlayer(peer,state);
        if(!p)return;
        if(state.tx){
            // An in-order application request may arrive before the ACK for
            // a preview already sent. Never replace an unsent/deferred frame.
            if(state.tx->purpose!=TxPurpose::ClassPreview||!state.tx->attempts)return;
            state.tx.reset();
            std::cout<<"[legacy] Class preview progress inferred from spawn request; no explicit ACK.\n";
        }
        bool allowed=state.selectedClass&&state.selectedClass->matches(p->game);
        if(allowed)allowed=world_.approveLegacySpawn(p->id,state.playerGeneration);
        p=currentPlayer(peer,state);
        if(!p){failLocal(peer,state,"timeout");return;}
        // Match the actual class shown to the peer even if a script changed
        // spawn data during its approval callback. Reselect before retrying.
        if(!state.selectedClass||!state.selectedClass->matches(p->game)){
            allowed=false;state.selectedClass.reset();
        }
        if(!queueRpc(state,legacy::makeSpawnResponse(allowed),TxPurpose::SpawnDecision,now)){
            failLocal(peer,state,"timeout");return;
        }
        state.spawnAuthorized=allowed;
        state.spawnGrantSent=false;
        progress(peer,state,now);
        std::cout<<"[legacy] RPC 129 spawn decision queued: "<<(allowed?"allowed":"denied")<<".\n";
    }
    void receiveSpawnConfirmation(Peer peer,Opening& state,const legacy::Frame& frame,Clock::time_point now){
        if(!spawnEnabled_||state.failed||!legacy::parseEmptyRpc(frame,52)||
           !rememberRpc(state,frame.sequence)||!state.spawnAuthorized||
           !state.spawnGrantSent||state.spawnCompleted)return;
        auto* p=currentPlayer(peer,state);
        if(!p||!state.selectedClass||!state.selectedClass->matches(p->game)){
            failLocal(peer,state,"timeout");return;
        }
        if(state.tx){
            if(state.tx->purpose!=TxPurpose::SpawnDecision||!state.tx->attempts)return;
            state.tx.reset();
            std::cout<<"[legacy] Spawn decision progress inferred from RPC 52; no explicit ACK.\n";
        }
        state.spawnCompleted=true;
        if(!world_.completeLegacySpawn(p->id,state.playerGeneration)){
            failLocal(peer,state,"timeout");return;
        }
        progress(peer,state,now);
        std::cout<<"[legacy] RPC 52 initial World spawn completed; OnPlayerSpawn dispatched. Awaiting valid on-foot updates.\n";
    }
    bool rememberLive(Opening& state,std::uint16_t sequence){
        if(!state.liveHighest){
            state.liveHighest=sequence;state.liveSeen.set(0);return true;
        }
        const auto forward=static_cast<std::uint16_t>(sequence-*state.liveHighest);
        if(forward&&forward<0x8000u){
            if(forward>=state.liveSeen.size())state.liveSeen.reset();
            else state.liveSeen<<=forward;
            state.liveHighest=sequence;state.liveSeen.set(0);return true;
        }
        const auto back=static_cast<std::uint16_t>(*state.liveHighest-sequence);
        if(back>=state.liveSeen.size()||state.liveSeen.test(back))return false;
        state.liveSeen.set(back);return true;
    }
    void receiveText(Peer peer,Opening& state,const legacy::Frame& frame,Clock::time_point now){
        if(!spawnEnabled_||state.failed||!state.spawnCompleted)return;
        auto* p=currentPlayer(peer,state);
        if(!p)return;
        auto request=legacy::parseTextRequest(frame);
        if(!request||!rememberLive(state,frame.sequence))return;
        if(now-state.chatWindow>=std::chrono::seconds(1)){
            state.chatWindow=now;state.chatCount=0;
        }
        if(state.chatCount>=8)return;
        ++state.chatCount;
        const auto id=p->id;
        const auto name=p->name;
        const bool decision=world_.legacyChat(id,state.playerGeneration,request->text,request->command);
        if(!currentPlayer(peer,state))return;
        progress(peer,state,now);
        if(request->command){
            if(!decision)world_.message(id,"Comando desconocido.",0xffffffffu);
            std::cout<<"[legacy] RPC 50 command dispatched.\n";
        }else{
            // Global test chat via RPC 93: no dependence on a remote avatar
            // already existing in the recipient's game client.
            if(decision){
                const auto line=name+": "+request->text;
                for(auto& [recipient,other]:pending_){
                    if(!other.spawnCompleted||other.failed)continue;
                    if(auto* target=currentPlayer(recipient,other))world_.message(target->id,line,0xffffffffu);
                }
            }
            std::cout<<"[legacy] RPC 101 chat dispatched; default broadcast="<<(decision?"yes":"no")<<".\n";
        }
    }
    void queueClientMessage(Peer peer,Opening& state,Clock::time_point now){
        if(state.tx||!state.spawnCompleted||state.failed)return;
        auto* p=currentPlayer(peer,state);if(!p)return;
        // Every message remains in the ordinary World UI queue. Capture a
        // cursor per legacy connection to avoid consuming native UI history.
        if(!state.messageRemainder.empty()){
            if(queueRpc(state,legacy::makeClientMessage(state.messageRemainder,state.remainderColor),
                        TxPurpose::ClientMessage,now))state.messageRemainder.clear();
            return;
        }
        for(const auto& msg:p->game.messages){
            if(msg.serial<=state.lastMessageSerial)continue;
            const auto color=msg.color.value_or(0xffffffffu);
            const std::string_view text=msg.text;
            if(queueRpc(state,legacy::makeClientMessage(text.substr(0,144),color),TxPurpose::ClientMessage,now)){
                state.lastMessageSerial=msg.serial;
                if(text.size()>144){state.messageRemainder=std::string(text.substr(144));state.remainderColor=color;}
            }
            return;
        }
    }
    void receiveOnFoot(Peer peer,Opening& state,const legacy::Frame& frame,Clock::time_point now){
        if(!spawnEnabled_||state.failed||!state.spawnCompleted)return;
        auto* p=currentPlayer(peer,state);
        if(!p||!p->game.alive||!p->game.controllable||p->vehicleId)return;
        auto pos=legacy::parseOnFootPosition(frame);
        if(!pos)return;
        // Modular freshness check also accepts the 65535 -> 0 wrap.
        // A duplicate or older frame cannot move the player or extend the lease.
        if(state.lastFootSequence){
            const auto delta=static_cast<std::uint16_t>(frame.sequence-*state.lastFootSequence);
            if(!delta||delta>=0x8000u)return;
        }
        if(!rememberLive(state,frame.sequence))return;
        const bool first=!state.lastFootSequence;
        if(p->position.x!=pos->x||p->position.y!=pos->y||p->position.z!=pos->z){
            if(!world_.setPosition(p->id,*pos,true))return;
        }
        state.lastFootSequence=frame.sequence;
        progress(peer,state,now);
        if(first)std::cout<<"[legacy] Active on-foot session: packet 207 accepted; World position updates enabled. No peer replication.\n";
    }
    void tryJoin(Peer peer,Opening& state,Clock::time_point now){
        if(!state.joinRequest||!state.arrivalSeen||state.playerGeneration||state.failed)return;
        // No native session token: the native text RPC path cannot use this player.
        auto* player=world_.join(peer,state.joinRequest->name,"",now);
        state.joinRequest.reset();
        if(!player){
            state.failed=true;state.tx.reset();
            std::cout<<"[legacy] Application join refused (capacity, duplicate name or endpoint).\n";
            return;
        }
        state.playerGeneration=player->generation;
        state.deadline=now+lifetime;
        state.tx.reset(); // A valid join implies receipt of transport acceptance.
        std::cout<<"[legacy] RPC 25 validated; World player created (id="<<player->id
                 <<"); script connect dispatched; client initialization pending.\n";
        if(initEnabled_){
            legacy::VehicleModelFlags models{};
            for(const auto& [id,v]:world_.entities().vehicles())
                if(v.model>=400&&v.model<=611)models[v.model-400]=1;
            if(!queueRpc(state,legacy::makePlayerInit(player->id,hostname_,tickRate_,models),TxPurpose::InitGame,now)){
                failLocal(peer,state,"timeout");return;
            }
            std::cout<<"[legacy] RPC 139 InitGame queued; one local class preview, no gameplay.\n";
        }
    }
    void receiveJoin(Peer peer,Opening& state,const legacy::Frame& frame,Clock::time_point now){
        if(!joinEnabled_||!state.proofVerified||!state.acceptedSent||state.failed||
            state.playerGeneration||state.joinRequest)return;
        auto request=legacy::parseJoin(frame,state.joinToken);
        if(!request){
            if(!state.joinRejected){
                state.joinRejected=true;
                std::cout<<"[legacy] RPC envelope/join rejected or unsupported; no application admission.\n";
            }
            return;
        }
        state.joinRequest=std::move(request);
        tryJoin(peer,state,now);
    }
    static void append16(std::string& out,unsigned value){
        out.push_back(static_cast<char>(value&255));out.push_back(static_cast<char>((value>>8)&255));
    }
    static void append32(std::string& out,std::uint32_t value){
        for(unsigned i=0;i<4;++i)out.push_back(static_cast<char>((value>>(8*i))&255));
    }
    void queue(Opening& state,std::string_view payload,TxPurpose purpose,Clock::time_point now){
        auto sequence=state.nextSequence++;
        state.tx=Transmission{sequence,legacy::makeReliableFrame(sequence,payload),now,0,purpose};
    }
    std::string freshChallenge(){
        constexpr char hex[]="0123456789ABCDEF";
        std::random_device entropy;
        std::uniform_int_distribution<unsigned> digit(0,15);
        std::string value(16,'0');
        for(char& c:value)c=hex[digit(entropy)];
        return value;
    }
    void beginProof(Opening& state,Clock::time_point now){
        state.challenge=freshChallenge();
        std::string payload{static_cast<char>(authKey),static_cast<char>(state.challenge.size()+1)};
        payload+=state.challenge;payload.push_back(0);
        queue(state,payload,TxPurpose::Challenge,now);
        std::cout<<"[legacy] Compatibility challenge queued (not account authentication).\n";
    }
    std::optional<std::uint16_t> reserveTransportIndex() const{
        for(std::uint16_t n=0;n<maxPending;++n){
            bool used=false;
            for(const auto& item:pending_)if(item.second.transportIndex==n){used=true;break;}
            if(!used)return n;
        }
        return std::nullopt;
    }
    void verifyProof(Peer peer,Opening& state,const legacy::Frame& frame,Clock::time_point now){
        if(!state.challengeSent||state.proofVerified||state.failed)return;
        // Only exact, reliable, byte-aligned responses to our fresh challenge.
        if(!frame.reliable()||frame.payloadBits!=42*8||frame.payload.size()!=42||
            byte(frame.payload[1])!=40||
            !legacy::verifyClientProof(state.challenge,std::string_view(frame.payload).substr(2))){
            state.failed=true;state.tx.reset();state.challenge.clear();
            std::cout<<"[legacy] Compatibility proof rejected; no session admitted.\n";
            return;
        }
        state.transportIndex=reserveTransportIndex();
        if(!state.transportIndex){
            state.failed=true;state.tx.reset();state.challenge.clear();return;
        }
        state.proofVerified=true;
        state.challenge.clear();
        state.tx.reset(); // A valid proof confirms receipt, even if its ACK was lost.
        state.deadline=now+lifetime;
        do{state.joinToken=static_cast<std::uint32_t>(random_());}while(!state.joinToken);
        std::string accepted(1,static_cast<char>(connectionAccepted));
        accepted.append(reinterpret_cast<const char*>(&peer.ip),sizeof(peer.ip));
        append16(accepted,peer.port);
        append16(accepted,*state.transportIndex);
        append32(accepted,state.joinToken);
        queue(state,accepted,TxPurpose::Acceptance,now);
        std::cout<<"[legacy] Compatibility proof verified; transport acceptance queued (no World player).\n";
    }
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
    explicit LegacyHandshake(const Config& config,World& world):portMask_((config.port&255)^0xcc),authEnabled_(config.legacyAuth),joinEnabled_(config.legacyJoin),initEnabled_(config.legacyInit),spawnEnabled_(config.legacySpawn),hostname_(config.hostname),tickRate_(config.tickRate),activeLifetime_(config.timeoutSeconds),world_(world){}
    const char* name()const override{return "legacy-udp-proof-experimental";}
    bool accepts(std::string_view input)const override{return input.size()>=2;}
    void tick(Clock::time_point now)override{
        std::erase_if(pending_,[&](const auto& entry){
            const auto& state=entry.second;
            if(now>=state.deadline){
                if(state.playerGeneration&&state.spawnCompleted){
                    std::cout<<"[legacy] Spawned session expired: no valid on-foot activity.\n";
                }else if(state.playerGeneration){
                    std::cout<<"[legacy] Provisional session expired; phase="
                             <<(state.spawnCompleted?"spawn-completed":state.spawnAuthorized?"spawn-authorized":
                               state.selectedClass?"class-selected":state.initConfirmed?"awaiting-class":
                               state.initSent?"awaiting-init-ack":"joined")<<".\n";
                }
                dropPlayer(entry.first,state,"timeout");return true;
            }
            if(state.playerGeneration){
                auto* p=world_.get(entry.first);
                return !p||p->generation!=state.playerGeneration;
            }
            return false;
        });
    }
    std::vector<Datagram> pollOutgoing(Clock::time_point now)override{
        std::vector<Datagram> out;
        for(auto& [peer,state]:pending_){
            if(state.failed||now>=state.deadline)continue;
            queueClientMessage(peer,state,now);
            if(!state.tx||now<state.tx->due)continue;
            auto& tx=*state.tx;
            if(tx.attempts>=maxTransmissions){
                const bool admitted=state.playerGeneration!=0;
                failLocal(peer,state,"timeout");state.challenge.clear();
                std::cout<<"[legacy] Reliable transport delivery timed out; "
                         <<(admitted?"provisional World player removed.":"session not admitted.")<<"\n";
                continue;
            }
            if(tx.wire.empty())continue;
            out.push_back({peer,tx.wire});
            if(tx.attempts==0){
                if(tx.purpose==TxPurpose::Challenge)state.challengeSent=true;
                if(tx.purpose==TxPurpose::Acceptance)state.acceptedSent=true;
                if(tx.purpose==TxPurpose::InitGame)state.initSent=true;
                if(tx.purpose==TxPurpose::SpawnDecision&&state.spawnAuthorized)state.spawnGrantSent=true;
                if(tx.purpose!=TxPurpose::ClientMessage)std::cout<<"[legacy] Reliable outbound frame queued for UDP send; sequence="<<tx.sequence<<".\n";
            }else if(tx.attempts==1){
                std::cout<<"[legacy] Reliable outbound frame retransmitted; sequence="<<tx.sequence<<".\n";
            }
            tx.due=now+std::chrono::milliseconds(500u*(1u<<tx.attempts));
            ++tx.attempts;
        }
        return out;
    }
    std::string handle(Peer peer,std::string_view input,Clock::time_point now)override{
        auto body=decode(input);
        if(body.empty())return {};
        auto it=pending_.find(peer);
        if(it!=pending_.end()&&now>=it->second.deadline){
            dropPlayer(peer,it->second,"timeout");pending_.erase(it);it=pending_.end();
        }
        if(body.size()==3&&byte(body[0])==openRequest){
            unsigned response=byte(body[1])|(byte(body[2])<<8);
            if(it==pending_.end()){
                if(response!=0&&response!=cookieMask)return {};
                if(pending_.size()>=maxPending)return {};
                Opening opening{};opening.cookie=newCookie();opening.deadline=now+lifetime;
                auto inserted=pending_.emplace(peer,std::move(opening));
                it=inserted.first;
                std::cout<<"[legacy] Opening cookie issued.\n";
            }
            auto& state=it->second;
            if(response==(state.cookie^cookieMask)){
                if(!state.verified){
                    state.verified=true;
                    if(authEnabled_)state.deadline=now+lifetime;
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
        if(state.tx&&state.tx->attempts>0&&datagram->acknowledges(state.tx->sequence)){
            const auto purpose=state.tx->purpose;
            if(purpose!=TxPurpose::ClientMessage)std::cout<<"[legacy] Client ACK confirmed server sequence="<<state.tx->sequence<<".\n";
            state.tx.reset();
            if(purpose==TxPurpose::InitGame)confirmInit(peer,state,now,true);
            if(purpose==TxPurpose::SpawnDecision)progress(peer,state,now);
            if(purpose==TxPurpose::ClassPreview){
                progress(peer,state,now);
                if(state.deferredClass){
                    auto index=*state.deferredClass;state.deferredClass.reset();
                    preview(peer,state,index,now);
                }
            }
        }
        for(const auto& frame:datagram->frames){
            if(frame.messageType==connectionRequest&&frame.reliable()&&frame.payloadBits==8&&!state.requestSeen){
                state.requestSeen=true;
                std::cout<<"[legacy] Client connection request identified; authentication pending.\n";
                if(authEnabled_&&!state.failed)beginProof(state,now);
            }
            if(authEnabled_&&frame.messageType==authKey)verifyProof(peer,state,frame,now);
            if(frame.messageType==newIncoming&&frame.reliable()&&frame.payloadBits==56&&state.proofVerified&&state.acceptedSent&&!state.failed&&!state.arrivalSeen){
                state.arrivalSeen=true;
                std::cout<<"[legacy] Client reported transport arrival; application join/RPC pending.\n";
                tryJoin(peer,state,now);
            }
            if(frame.messageType==rpc){
                if(state.playerGeneration){
                    // Bounded metadata trace after join; never retain or output raw payloads.
                    if(state.diagnosticFrames<16&&frame.payloadBits>=16&&frame.payload.size()>=2){
                        ++state.diagnosticFrames;
                        std::cout<<"[legacy] Post-join RPC "<<byte(frame.payload[1])
                                 <<"; frame bits="<<frame.payloadBits
                                 <<", reliability="<<unsigned(frame.reliability)<<".\n";
                        const auto id=byte(frame.payload[1]);
                        if(id==128&&!legacy::parseClassRequest(frame))
                            std::cout<<"[legacy] RPC 128 rejected: invalid length, envelope or reliability.\n";
                        if((id==129||id==52)&&!legacy::parseEmptyRpc(frame,static_cast<std::uint8_t>(id)))
                            std::cout<<"[legacy] RPC "<<id
                                     <<" rejected: invalid empty RPC envelope or reliability.\n";
                    }
                    receiveClass(peer,state,frame,now);
                    receiveSpawnRequest(peer,state,frame,now);
                    receiveSpawnConfirmation(peer,state,frame,now);
                    receiveText(peer,state,frame,now);
                }else receiveJoin(peer,state,frame,now);
            }
            if(frame.messageType==207)receiveOnFoot(peer,state,frame,now);
            if(frame.messageType==disconnect&&frame.reliable()&&frame.payloadBits==8&&state.playerGeneration){
                dropPlayer(peer,state,"quit");state.playerGeneration=0;
                state.failed=true;state.tx.reset();state.joinRequest.reset();state.deferredClass.reset();
            }
        }
        auto ack=legacy::makeAcknowledgements(*datagram);
        if(!ack.empty()&&!state.acked){
            state.acked=true;
            std::cout<<"[legacy] Reliable transport ACK prepared; no authenticated session.\n";
        }
        // The opt-in RPC 25 path admits a transient local World player.
        // Spawn, on-foot position and chat are opt-in; avatar replication,
        // vehicle sync and account authentication remain unsupported.
        return ack;
    }
};
}
std::unique_ptr<Protocol> makeLegacyHandshake(const Config& config,World& world){
    return std::make_unique<LegacyHandshake>(config,world);
}
}
