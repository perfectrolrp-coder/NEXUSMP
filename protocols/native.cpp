#include "engine/protocol.hpp"
#include "engine/scene.hpp"
#include <sstream>
#include <locale>
#include <random>
#include <iomanip>
#include <cmath>
#include <algorithm>
#include <charconv>
namespace engine {
namespace {
class Native final:public Protocol {
    struct Pending {std::string name,code;Clock::time_point created;};
    World& world_;
    SceneCache scene_;
    bool combat_;
    std::unordered_map<Peer,Pending,PeerHash> pending_;
    struct Replay {unsigned seq=0;std::string request,reply,session;Clock::time_point touched;bool closed=false;};
    std::unordered_map<Peer,Replay,PeerHash> replay_;
    std::string reliable(Peer peer,std::string_view packet,Clock::time_point now){
        auto split=packet.find(' ',4);
        if(split==std::string_view::npos||split==4||split-4>10||packet.size()>336)return {};
        unsigned seq=0;auto [end,ec]=std::from_chars(packet.data()+4,packet.data()+split,seq);
        if(ec!=std::errc{}||end!=packet.data()+split||!seq||seq>2147483647)return {};
        auto request=packet.substr(split+1);
        if(request.empty()||request.size()>316||std::any_of(request.begin(),request.end(),[](unsigned char c){return c<32||c>126;}))return {};
        auto answer=[&](std::string_view payload){return "ME2 "+std::to_string(seq)+" "+std::string(payload);};
        auto it=replay_.find(peer);
        auto* player=world_.get(peer);
        if(it!=replay_.end()&&!it->second.session.empty()&&!it->second.closed&&(!player||player->token!=it->second.session)){
            replay_.erase(it);it=replay_.end();
        }
        if(it!=replay_.end()&&it->second.closed&&seq==1&&request.starts_with("HELLO ")){
            replay_.erase(it);it=replay_.end();
        }
        if(it==replay_.end()){
            if(player||seq!=1||!request.starts_with("HELLO "))return answer("ME1 ERR SEQUENCE");
            if(replay_.size()>=1024)return answer("ME1 ERR BUSY");
            auto r=execute(peer,"ME1 "+std::string(request),now);
            if(r.starts_with("ME1 CHALLENGE "))replay_.emplace(peer,Replay{seq,std::string(request),r,{},now,false});
            return answer(r);
        }
        auto& state=it->second;
        if(seq==state.seq){
            if(request!=state.request)return answer("ME1 ERR SEQUENCE");
            state.touched=now;return answer(state.reply);
        }
        if(state.closed||seq!=state.seq+1)return answer("ME1 ERR SEQUENCE");
        if(!state.session.empty()){
            auto del=request.find(' ');auto tail=del==std::string_view::npos?std::string_view{}:request.substr(del+1);
            if(tail.substr(0,tail.find(' '))!=state.session)return answer("ME1 ERR SESSION");
        }else if(!request.starts_with("JOIN ")&&!request.starts_with("HELLO "))return answer("ME1 ERR CHALLENGE");
        auto r=execute(peer,"ME1 "+std::string(request),now);
        if(r.empty())return {};
        if(auto* joined=world_.get(peer);joined&&r.starts_with("ME1 WELCOME "))state.session=joined->token;
        state.closed=r=="ME1 BYE";state.seq=seq;state.request=request;state.reply=r;state.touched=now;
        return answer(r);
    }
    std::random_device random_;
    std::string token(){
        std::ostringstream s;
        for(int i=0;i<4;++i)s<<std::hex<<std::setw(8)<<std::setfill('0')<<static_cast<std::uint32_t>(random_());
        return s.str();
    }
    static bool validName(const std::string& s){
        return s.size()>=3&&s.size()<=24&&std::all_of(s.begin(),s.end(),[](char c){
            return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';
        });
    }
public:
    explicit Native(World& world,bool combat):world_(world),scene_(world),combat_(combat){}
    const char* name() const override{return "native-v1";}
    bool accepts(std::string_view s) const override{return s.starts_with("ME1 ")||s.starts_with("ME2 ");}
    void tick(Clock::time_point now) override{
        scene_.tick(now);
        std::erase_if(pending_,[&](const auto& p){return now-p.second.created>=std::chrono::seconds(5);});
        std::erase_if(replay_,[&](const auto& p){
            return (!world_.get(p.first)||p.second.closed||p.second.session.empty())&&now-p.second.touched>=std::chrono::seconds(6);
        });
    }
    std::string handle(Peer peer,std::string_view packet,Clock::time_point now) override {
        if(packet.starts_with("ME2 "))return reliable(peer,packet,now);
        auto it=replay_.find(peer);
        if(it!=replay_.end()&&!it->second.session.empty()&&!it->second.closed&&world_.get(peer))return "ME1 ERR USE_ME2";
        return execute(peer,packet,now);
    }
private:
    std::string execute(Peer peer,std::string_view packet,Clock::time_point now) {
        if(packet.size()>((packet.starts_with("ME1 SAYHEX ")||packet.starts_with("ME1 COMMANDHEX ")||packet.starts_with("ME1 DRESPHEX "))?320u:256u)||std::any_of(packet.begin(),packet.end(),[](unsigned char c){return c<32||c>126;}))return {};
        std::istringstream in{std::string(packet.substr(4))}; in.imbue(std::locale::classic());
        std::string cmd,arg,extra; in>>cmd;
        if(cmd=="HELLO"){
            if(!(in>>arg)||in>>extra||!validName(arg))return "ME1 ERR BAD_NAME";
            if(world_.get(peer))return "ME1 ERR ALREADY_CONNECTED";
            if(world_.count()>=world_.capacity())return "ME1 ERR FULL";
            if(world_.nameInUse(arg))return "ME1 ERR NAME_IN_USE";
            if(pending_.size()>=256&&!pending_.contains(peer))return "ME1 ERR BUSY";
            auto it=pending_.find(peer);
            if(it!=pending_.end()&&it->second.name==arg&&now-it->second.created<std::chrono::seconds(5))return "ME1 CHALLENGE "+it->second.code;
            auto code=token();pending_[peer]={arg,code,now};
            return "ME1 CHALLENGE "+code;
        }
        if(!(in>>arg))return "ME1 ERR BAD_PACKET";
        if(cmd=="JOIN"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            auto it=pending_.find(peer);
            if(it==pending_.end()||it->second.code!=arg||now-it->second.created>=std::chrono::seconds(5))return "ME1 ERR CHALLENGE";
            auto name=it->second.name;
            auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(now-it->second.created).count();
            pending_.erase(it);
            auto* player=world_.join(peer,name,token(),now);
            if(!player)return "ME1 ERR JOIN_REJECTED";
            player->joinLatencyMs=static_cast<unsigned>(std::max<std::int64_t>(0,elapsed));
            return "ME1 WELCOME "+std::to_string(player->id)+" "+player->token;
        }
        auto* player=world_.get(peer);
        if(!player||player->token!=arg)return "ME1 ERR SESSION";
        if(cmd=="PING"||cmd=="QUIT"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            if(cmd=="QUIT"){world_.leave(peer);return "ME1 BYE";}
            player->seen=now;return "ME1 PONG";
        }
        if(cmd=="CAPS"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            player->seen=now;
            return "ME1 CAPS "+std::to_string(world_.physicsEnabled()?1:0)+" "+std::to_string(world_.physicsFloor());
        }
        if(cmd=="MOTION"){
            int x,y;unsigned jump;
            if(!(in>>x>>y>>jump)||in>>extra||x < -1000||x > 1000||y < -1000||y > 1000||jump>1)return "ME1 ERR BAD_INPUT";
            if(!world_.physicsEnabled())return "ME1 ERR MOTION_DISABLED";
            player->seen=now;
            if(!world_.acceptMotion(player->id,x,y,jump,now))return "ME1 ERR BAD_INPUT";
            return world_.motionSnapshot(player->id);
        }
        if(cmd=="POS"){
            if(world_.physicsEnabled())return "ME1 ERR AUTHORITATIVE_MOVEMENT";
            float x,y,z;
            if(!(in>>x>>y>>z)||in>>extra||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||std::abs(x)>20000||std::abs(y)>20000||std::abs(z)>20000)
                return "ME1 ERR BAD_POSITION";
            player->seen=now;if(!world_.setPosition(player->id,{x,y,z},true))return "ME1 ERR BAD_POSITION";
            return "ME1 OK";
        }
        if(cmd=="SAYHEX"||cmd=="COMMANDHEX"){
            std::string encoded,decoded;
            if(!(in>>encoded)||in>>extra||encoded.empty()||encoded.size()>240||encoded.size()%2)return "ME1 ERR BAD_TEXT";
            for(std::size_t off=0;off<encoded.size();off+=2){
                unsigned byte=0;const char* start=encoded.data()+off;
                auto [end,ec]=std::from_chars(start,start+2,byte,16);
                if(ec!=std::errc{}||end!=start+2||byte<32||byte==127)return "ME1 ERR BAD_TEXT";
                decoded.push_back(static_cast<char>(byte));
            }
            if(decoded.find_first_not_of(' ')==std::string::npos)return "ME1 ERR BAD_TEXT";
            player->seen=now;
            bool ok=cmd=="SAYHEX"?world_.text(player->id,decoded):world_.command(player->id,decoded);
            return ok?"ME1 OK":(cmd=="SAYHEX"?"ME1 ERR BAD_TEXT":"ME1 ERR COMMAND");
        }
        if(cmd=="SAY"){
            std::string message;std::getline(in,message);
            if(!message.empty()&&message[0]==' ')message.erase(0,1);
            if(message.empty()||message.size()>120||message.find_first_not_of(' ')==std::string::npos)return "ME1 ERR BAD_TEXT";
            player->seen=now;world_.text(player->id,message);return "ME1 OK";
        }
        if(cmd=="SCENE"||cmd=="SCENEEND"){
            std::string serialText,indexText;std::uint64_t serial=0;unsigned index=0;
            if(!(in>>serialText))return "ME1 ERR BAD_CURSOR";
            auto parse=[](const std::string& text,auto& value){
                auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),value);
                return ec==std::errc{}&&end==text.data()+text.size();
            };
            if(!parse(serialText,serial))return "ME1 ERR BAD_CURSOR";
            if(cmd=="SCENE"){
                if(!(in>>indexText)||!parse(indexText,index)||in>>extra)return "ME1 ERR BAD_CURSOR";
                player->seen=now;return scene_.page(*player,serial,index,now);
            }
            if(!serial||in>>extra)return "ME1 ERR BAD_CURSOR";
            player->seen=now;return scene_.end(*player,serial,now);
        }
        if(cmd=="VIEW"){
            unsigned cursor;
            if(!(in>>cursor)||in>>extra||cursor>2000257)return "ME1 ERR BAD_CURSOR";
            player->seen=now;return world_.view(player->id,cursor);
        }
        if(cmd=="DYNAMIC"||cmd=="PICKUP"){
            unsigned value;if(!(in>>value)||in>>extra||value>DynamicStore::maxId)return "ME1 ERR BAD_DYNAMIC";
            player->seen=now;
            if(cmd=="PICKUP")return world_.collectDynamicPickup(player->id,value,now)?"ME1 OK":"ME1 ERR PICKUP";
            return world_.dynamic().page(player->id,player->dimension,player->position,value);
        }
        if(cmd=="VEHICLE"||cmd=="PLAYEREX"){
            unsigned id;if(!(in>>id)||in>>extra||id>(cmd=="VEHICLE"?EntityStore::maxId:255u))return "ME1 ERR BAD_PACKET";
            player->seen=now;
            return cmd=="VEHICLE"?world_.vehicleDetail(player->id,id):world_.playerExtra(player->id,id);
        }
        if(cmd=="STATE"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            player->seen=now;
            return "ME1 STATE "+std::to_string(player->dimension.world)+" "+std::to_string(player->dimension.interior)+" "+std::to_string(player->vehicleId);
        }
        if(cmd=="ENTER"){
            if(world_.physicsEnabled())return "ME1 ERR DRIVING_NOT_IMPLEMENTED";
            unsigned id,seat=0;
            if(!(in>>id)||id==0||id>EntityStore::maxId)return "ME1 ERR BAD_VEHICLE";
            in>>std::ws;
            if(!in.eof()&&(!(in>>seat)||in>>extra||seat>7))return "ME1 ERR BAD_VEHICLE";
            player->seen=now;
            return world_.enterVehicle(player->id,id,true,seat)?"ME1 OK":"ME1 ERR VEHICLE_UNAVAILABLE";
        }
        if(cmd=="EXIT"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            player->seen=now;
            return world_.exitVehicle(player->id,true)?"ME1 OK":"ME1 ERR NOT_IN_VEHICLE";
        }
        if(cmd=="PROFILE"||cmd=="LOADOUT"||cmd=="SPAWN"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            player->seen=now;
            if(cmd=="PROFILE")return world_.profile(player->id);
            if(cmd=="LOADOUT")return world_.loadout(player->id);
            return world_.spawn(player->id,true)?"ME1 OK":"ME1 ERR SPAWN";
        }
        if(cmd=="DETAIL"){
            unsigned id;if(!(in>>id)||in>>extra||id>=world_.capacity())return "ME1 ERR BAD_PACKET";
            player->seen=now;return world_.visibleProfile(player->id,id);
        }
        if(cmd=="SELECT"||cmd=="ATTACK"){
            unsigned val;if(!(in>>val)||in>>extra||val>256)return "ME1 ERR BAD_PACKET";
            player->seen=now;
            if(cmd=="SELECT")return world_.selectWeapon(player->id,val)?"ME1 OK":"ME1 ERR WEAPON";
            return combat_&&world_.attack(player->id,val,now)?"ME1 OK":"ME1 ERR ATTACK";
        }
        if(cmd=="COMMAND"){
            std::string text;std::getline(in,text);if(!text.empty()&&text.front()==' ')text.erase(0,1);
            player->seen=now;return world_.command(player->id,text)?"ME1 OK":"ME1 ERR COMMAND";
        }
        if(cmd=="UI"){
            unsigned cursor,after;if(!(in>>cursor>>after)||in>>extra||cursor>65536)return "ME1 ERR BAD_CURSOR";
            player->seen=now;return world_.ui(player->id,cursor,after);
        }
        if(cmd=="CHECKPOINT"||cmd=="GTEXT"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            player->seen=now;return cmd=="CHECKPOINT"?world_.checkpointPage(player->id):world_.gameTextPage(player->id,now);
        }
        if(cmd=="MAPICON"){
            unsigned cursor;if(!(in>>cursor)||in>>extra||cursor>100)return "ME1 ERR BAD_CURSOR";
            player->seen=now;return world_.mapIconPage(player->id,cursor);
        }
        if(cmd=="LDIALOG"||cmd=="PTD"){
            unsigned cursor;if(!(in>>cursor)||in>>extra||cursor>(cmd=="LDIALOG"?4096:256))return "ME1 ERR BAD_CURSOR";
            player->seen=now;return cmd=="LDIALOG"?world_.legacyDialogPage(player->id,cursor):world_.textdrawPage(player->id,cursor);
        }
        if(cmd=="DRESPHEX"){
            unsigned serial,response;int listitem;std::string encoded,decoded;
            if(!(in>>serial>>response>>listitem>>encoded)||in>>extra||response>1||encoded.size()>240)
                return "ME1 ERR BAD_PACKET";
            if(encoded!="-"){
                if(encoded.empty()||encoded.size()%2)return "ME1 ERR BAD_TEXT";
                for(std::size_t off=0;off<encoded.size();off+=2){
                    unsigned byte=0;const char* start=encoded.data()+off;
                    auto [end,ec]=std::from_chars(start,start+2,byte,16);
                    if(ec!=std::errc{}||end!=start+2||byte<32||byte==127)return "ME1 ERR BAD_TEXT";
                    decoded.push_back(static_cast<char>(byte));
                }
            }
            player->seen=now;
            return world_.legacyDialogResponse(player->id,serial,response,listitem,decoded)?"ME1 OK":"ME1 ERR DIALOG";
        }
        if(cmd=="DRESP"){
            unsigned serial,response;int listitem;
            if(!(in>>serial>>response>>listitem)||response>1)return "ME1 ERR BAD_PACKET";
            std::string text;std::getline(in,text);if(!text.empty()&&text.front()==' ')text.erase(0,1);
            player->seen=now;return world_.legacyDialogResponse(player->id,serial,response,listitem,text)?"ME1 OK":"ME1 ERR DIALOG";
        }
        if(cmd=="RESP"){
            unsigned serial,response;if(!(in>>serial>>response)||response>1)return "ME1 ERR BAD_PACKET";
            std::string text;std::getline(in,text);if(!text.empty()&&text.front()==' ')text.erase(0,1);
            player->seen=now;return world_.dialogResponse(player->id,serial,response,text)?"ME1 OK":"ME1 ERR DIALOG";
        }
        if(cmd=="GETPOS"){
            if(in>>extra)return "ME1 ERR BAD_PACKET";
            player->seen=now;
            return "ME1 POSITION "+std::to_string(player->position.x)+" "+std::to_string(player->position.y)+" "+std::to_string(player->position.z);
        }
        return "ME1 ERR UNKNOWN";
    }
};
}
std::unique_ptr<Protocol> makeNative(World& world,bool combat){return std::make_unique<Native>(world,combat);}
}
