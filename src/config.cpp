#include "engine/config.hpp"
#include <fstream>
#include <charconv>
#include <stdexcept>
#include <unordered_set>
#include <sstream>
#include <locale>
#include <cmath>
#include <algorithm>
namespace engine {
static std::string trim(std::string s) {
    auto a=s.find_first_not_of(" \t\r\n"), b=s.find_last_not_of(" \t\r\n");
    return a==std::string::npos ? "" : s.substr(a,b-a+1);
}
static unsigned number(const std::string& s,unsigned lo,unsigned hi) {
    unsigned n=0; auto [p,ec]=std::from_chars(s.data(),s.data()+s.size(),n);
    if(ec!=std::errc{}||p!=s.data()+s.size()||n<lo||n>hi) throw std::runtime_error("Invalid number: "+s);
    return n;
}
static float real(const std::string& s,float lo,float hi){
    std::istringstream in(s);in.imbue(std::locale::classic());
    float n;std::string extra;
    if(!(in>>n)||in>>extra||!std::isfinite(n)||n<lo||n>hi)throw std::runtime_error("Invalid real: "+s);
    return n;
}
static void colliders(PhysicsSettings& physics,const std::string& value){
    if(value.empty())return;
    std::istringstream models(value);std::string row;
    if(value.back()==',')throw std::runtime_error("Invalid collision_models");
    while(std::getline(models,row,',')){
        std::replace(row.begin(),row.end(),':',' ');
        std::istringstream fields(row);fields.imbue(std::locale::classic());
        std::string model,x,y,h,extra;
        if(!(fields>>model>>x>>y>>h)||fields>>extra||physics.models.size()>=64)throw std::runtime_error("Invalid collision_models");
        auto id=number(model,1,65535);
        if(!physics.models.emplace(id,CollisionModel{real(x,.05f,50),real(y,.05f,50),real(h,.05f,100)}).second)throw std::runtime_error("Duplicate collider model");
    }
}
Config Config::load(const std::string& path) {
    std::ifstream f(path); if(!f) throw std::runtime_error("Cannot open config: "+path);
    Config c; std::string line; std::unordered_set<std::string> keys; unsigned index=0;
    while(std::getline(f,line)) {
        ++index; line=trim(line); if(line.empty()||line[0]=='#') continue;
        auto pos=line.find('='); if(pos==std::string::npos) throw std::runtime_error("Expected key=value at line "+std::to_string(index));
        auto k=trim(line.substr(0,pos)),v=trim(line.substr(pos+1));
        if(!keys.insert(k).second) throw std::runtime_error("Duplicate config key: "+k);
        if(k=="bind") c.bind=v;
        else if(k=="port") c.port=static_cast<std::uint16_t>(number(v,1,65535));
        else if(k=="max_players") c.maxPlayers=number(v,1,256);
        else if(k=="tick_rate") c.tickRate=number(v,10,60);
        else if(k=="timeout_seconds") c.timeoutSeconds=number(v,5,300);
        else if(k=="stream_distance") c.streamDistance=number(v,50,1500);
        else if(k=="chat_radius") c.chatRadius=number(v,1,200);
        else if(k=="chat_auto_broadcast"){
            if(v!="true"&&v!="false")throw std::runtime_error("chat_auto_broadcast must be true or false");
            c.chatAutoBroadcast=v=="true";
        }
        else if(k=="rp_chat_commands"){
            if(v!="true"&&v!="false")throw std::runtime_error("rp_chat_commands must be true or false");
            c.rpChatCommands=v=="true";
        }
        else if(k=="native_physics"){
            if(v!="true"&&v!="false")throw std::runtime_error("native_physics must be true or false");
            c.physics.enabled=v=="true";
        }
        else if(k=="physics_floor_z")c.physics.floorZ=real(v,-19000,19000);
        else if(k=="collision_models")colliders(c.physics,v);
        else if(k=="hostname") c.hostname=v;
        else if(k=="gamemode") c.gamemode=v;
        else if(k=="language") c.language=v;
        else if(k=="legacy_queries") {
            if(v!="true"&&v!="false") throw std::runtime_error("legacy_queries must be true or false");
            c.legacyQueries=v=="true";
        }
        else if(k=="legacy_spawn"){
            if(v!="true"&&v!="false")throw std::runtime_error("legacy_spawn must be true or false");
            c.legacySpawn=v=="true";
        }
        else if(k=="legacy_init"){
            if(v!="true"&&v!="false")throw std::runtime_error("legacy_init must be true or false");
            c.legacyInit=v=="true";
        }
        else if(k=="legacy_join"){
            if(v!="true"&&v!="false")throw std::runtime_error("legacy_join must be true or false");
            c.legacyJoin=v=="true";
        }
        else if(k=="legacy_auth"){
            if(v!="true"&&v!="false")throw std::runtime_error("legacy_auth must be true or false");
            c.legacyAuth=v=="true";
        }
        else if(k=="legacy_handshake"){
            if(v!="true"&&v!="false")throw std::runtime_error("legacy_handshake must be true or false");
            c.legacyHandshake=v=="true";
        }
        else if(k=="legacy_player_queries"){
            if(v!="true"&&v!="false")throw std::runtime_error("legacy_player_queries must be true or false");
            c.legacyPlayerQueries=v=="true";
        }
        else if(k=="plugin") c.plugin=v;
        else if(k=="lua_script") c.luaScript=v;
        else if(k=="lua_library") c.luaLibrary=v;
        else if(k=="pawn_script") c.pawnScript=v;
        else if(k=="storage_path") c.storagePath=v;
        else if(k=="storage_library") c.storageLibrary=v;
        else if(k=="allow_remote_development"){if(v!="true"&&v!="false")throw std::runtime_error("allow_remote_development must be true or false");c.allowRemoteDevelopment=v=="true";}
        else if(k=="mysql_library") c.mysqlLibrary=v;
        else if(k=="mysql_enabled"){if(v!="true"&&v!="false")throw std::runtime_error("mysql_enabled must be true or false");c.mysqlEnabled=v=="true";}
        else if(k=="dual_scripting") {
            if(v!="true"&&v!="false")throw std::runtime_error("dual_scripting must be true or false");
            c.dualScripting=v=="true";
        }
        else if(k=="combat") {
            if(v!="true"&&v!="false")throw std::runtime_error("combat must be true or false");
            c.combat=v=="true";
        }
        else throw std::runtime_error("Unknown config key: "+k);
    }
    for(const auto* s:{&c.hostname,&c.gamemode,&c.language}) {
        if(s->empty()||s->size()>100||s->find_first_of("\r\n\0",0,3)!=std::string::npos)
            throw std::runtime_error("Invalid server metadata");
    }
    if(!c.luaScript.empty()&&!c.pawnScript.empty()&&!c.dualScripting)throw std::runtime_error("Choose one gamemode: lua_script OR pawn_script");
    if(c.bind!="127.0.0.1"&&!c.allowRemoteDevelopment)throw std::runtime_error("Non-loopback bind requires allow_remote_development=true; do not expose this development server to the public Internet");
    if(c.legacySpawn&&!c.legacyInit)throw std::runtime_error("legacy_spawn requires legacy_init=true");
    if(c.legacyInit&&!c.legacyJoin)throw std::runtime_error("legacy_init requires legacy_join=true");
    if(c.legacyJoin&&!c.legacyAuth)throw std::runtime_error("legacy_join requires legacy_auth=true");
    if(c.legacyJoin&&(c.mysqlEnabled||!c.storagePath.empty()))throw std::runtime_error("legacy_join is experimental; disable persistent storage and MySQL");
    if(c.legacyAuth&&!c.legacyHandshake)throw std::runtime_error("legacy_auth requires legacy_handshake=true");
    if(c.legacyHandshake&&c.bind!="127.0.0.1")throw std::runtime_error("legacy_handshake requires bind=127.0.0.1 (experimental transport)");
    if(c.mysqlEnabled&&c.pawnScript.empty())throw std::runtime_error("mysql_enabled requires pawn_script");
    if(c.physics.enabled&&c.legacyHandshake)throw std::runtime_error("native_physics requires legacy_handshake=false (separate experimental modes)");
    return c;
}
}
