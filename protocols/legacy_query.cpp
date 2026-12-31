#include "engine/protocol.hpp"
#include <algorithm>
#include <vector>
namespace engine {
namespace {
void u16(std::string& s,unsigned n){s.push_back(static_cast<char>(n&255));s.push_back(static_cast<char>((n>>8)&255));}
void u32(std::string& s,unsigned n){u16(s,n&65535);u16(s,n>>16);}
void str32(std::string& s,const std::string& text){u32(s,static_cast<unsigned>(text.size()));s+=text;}
void str8(std::string& s,std::string_view text){s.push_back(static_cast<char>(text.size()));s+=text;}
class LegacyQuery final:public Protocol {
    const Config& c_;World& w_;
public:
    LegacyQuery(const Config& c,World& w):c_(c),w_(w){}
    const char* name()const override{return "samp-browser-query";}
    bool accepts(std::string_view s)const override{return s.starts_with("SAMP");}
    std::string handle(Peer,std::string_view packet,Clock::time_point) override{
        if(packet.size()<11)return {};
        const char op=packet[10];
        if(op=='p')return packet.size()==15?std::string(packet):std::string{};
        if(packet.size()!=11)return {};
        std::string out(packet);
        if(op=='i'){
            out.push_back(0);u16(out,w_.count());u16(out,w_.capacity());
            str32(out,c_.hostname);str32(out,c_.gamemode);str32(out,c_.language);
        }else if(op=='r'){
            u16(out,9);
            str8(out,"engine_version");str8(out,"1.0.0-rc21");
            str8(out,"protocol");str8(out,"native-v1");
            str8(out,"legacy_gameplay");str8(out,"unsupported");
            str8(out,"legacy_handshake");str8(out,c_.legacyHandshake?"experimental":"disabled");
            str8(out,"legacy_transport");str8(out,c_.legacyHandshake?"experimental-ack":"disabled");
            str8(out,"legacy_auth");str8(out,c_.legacyAuth?"experimental-proof":"disabled");
            str8(out,"legacy_join");str8(out,c_.legacyJoin?"experimental-rpc25":"disabled");
            str8(out,"legacy_init");str8(out,c_.legacyInit?"experimental-rpc139-class128":"disabled");
            str8(out,"legacy_spawn");str8(out,c_.legacySpawn?"experimental-rpc129-52":"disabled");
        }else if((op=='c'||op=='d')&&c_.legacyPlayerQueries){
            // Original implementation of the documented legacy browser packet layouts.
            // Cap response to 1200 bytes; include only the records actually present.
            std::vector<const Player*> players;
            for(const auto& [peer,p]:w_.players())players.push_back(&p);
            std::sort(players.begin(),players.end(),[](auto a,auto b){return a->id<b->id;});
            std::string rows;unsigned count=0;
            for(auto* p:players){
                std::string row;
                if(op=='d')row.push_back(static_cast<char>(p->id));
                str8(row,p->name);u32(row,p->game.score);
                if(op=='d')u32(row,p->joinLatencyMs);
                if(out.size()+2+rows.size()+row.size()>1200)break;
                rows+=row;++count;
            }
            u16(out,count);out+=rows;
        }else return {};
        return out;
    }
};
}
std::unique_ptr<Protocol> makeLegacyQuery(const Config& c,World& w){return std::make_unique<LegacyQuery>(c,w);}
}
