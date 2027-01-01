#include "engine/world.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <iomanip>
#include <locale>
#include <vector>
namespace engine {
static std::string lower(std::string s){
    for(auto& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
Player* World::get(Peer peer){
    auto it=players_.find(peer);return it==players_.end()?nullptr:&it->second;
}
Player* World::getById(unsigned id){
    return id<playersById_.size()?playersById_[id]:nullptr;
}
const Player* World::getById(unsigned id)const{
    return id<playersById_.size()?playersById_[id]:nullptr;
}
bool World::nameInUse(const std::string& name)const{
    auto n=lower(name);
    return std::any_of(players_.begin(),players_.end(),[&](const auto& p){return lower(p.second.name)==n;});
}
Player* World::join(Peer peer,const std::string& name,const std::string& token,Clock::time_point now){
    if(get(peer)||count()>=capacity_||nameInUse(name)||!nextPlayerGeneration_)return nullptr;
    const auto slot=std::find(playersById_.begin(),playersById_.end(),nullptr);
    if(slot==playersById_.end())return nullptr;
    const auto id=static_cast<unsigned>(slot-playersById_.begin());
    Player entry;entry.id=id;entry.name=name;entry.token=token;entry.seen=now;entry.generation=nextPlayerGeneration_++;
    auto [it,inserted]=players_.emplace(peer,std::move(entry));
    if(!inserted)return nullptr;
    auto* p=&it->second;playersById_[id]=p;
    emit({EventType::Connect,p->id,p->name,p->position,{}});
    return p;
}
bool World::leave(Peer peer,const std::string& reason){
    auto it=players_.find(peer);if(it==players_.end())return false;
    emit({EventType::Save,it->second.id,it->second.name,it->second.position,{}});
    PlayerEvent event{EventType::Disconnect,it->second.id,it->second.name,it->second.position,reason};
    exitVehicle(it->second.id,false);
    const auto id=event.playerId;playersById_[id]=nullptr;players_.erase(it);emit(std::move(event));dynamic_.eraseForPlayer(id);return true;
}
void World::expire(Clock::time_point now,unsigned timeout){
    std::vector<Peer> gone;
    for(const auto& [peer,p]:players_)if(now-p.seen>=std::chrono::seconds(timeout))gone.push_back(peer);
    for(auto peer:gone)leave(peer,"timeout");
}
void World::disconnectAll(){
    while(!players_.empty())leave(players_.begin()->first,"shutdown");
}
bool World::setPosition(unsigned id,Position pos,bool notify){
    if(!validPosition(pos))return false;
    auto* p=getById(id);if(!p||(notify&&(!p->game.alive||!p->game.controllable)))return false;
    if(p->vehicleId){
        if(notify){
            auto* vehicle=entities_.vehicle(p->vehicleId);
            if(!vehicle||vehicle->driver!=static_cast<int>(id)||p->vehicleSeat!=0)return false;
            auto now=Clock::now();
            float dt=std::chrono::duration<float>(now-vehicle->lastPositionAt).count();
            if(vehicle->lastPositionAt!=Clock::time_point{}&&dt>=0.01f&&dt<=2.0f){
                auto old=vehicle->position;
                auto limit=[](float value){return std::clamp(value,-500.0f,500.0f);};
                vehicle->velocity={limit((pos.x-old.x)/dt),limit((pos.y-old.y)/dt),limit((pos.z-old.z)/dt)};
            }else vehicle->velocity={};
            vehicle->lastPositionAt=now;vehicle->scriptedVelocity=false;
            // Move every occupant with the vehicle, never accept passenger movement.
            vehicle->position=pos;
            for(auto& [peer,occupant]:players_)if(occupant.vehicleId==vehicle->id)occupant.position=pos;
        }else exitVehicle(id,false);
    }
    p->position=pos;
    if(notify)emit({EventType::Position,p->id,p->name,pos,{}});
    return true;
}
bool World::text(unsigned id,const std::string& message){
    return dispatchChat(id,message,ChatMode::Normal);
}
bool World::dispatchChat(unsigned id,const std::string& text,ChatMode mode){
    auto* p=getById(id);
    if(!p||!validText(text,120)||text.find_first_not_of(' ')==std::string::npos||
       (p->token.empty()&&!p->legacySpawned))return false;
    const PlayerEvent event{EventType::Text,p->id,p->name,p->position,text};
    const auto generation=p->generation;
    bool allowed=true;
    if(legacyChatListener_)allowed=legacyChatListener_(event);
    else emit(event);
    p=getById(id);
    if(allowed&&p&&p->generation==generation)distributeChat(id,text,mode);
    return true;
}
bool World::roleplayCommand(unsigned id,const std::string& command){
    if(!chatAutoBroadcast_||!rpChatCommands_)return false;
    auto end=command.find(' ');
    const auto verb=lower(command.substr(0,end));
    ChatMode mode;
    if(verb=="/w"||verb=="/susurrar")mode=ChatMode::Whisper;
    else if(verb=="/s"||verb=="/gritar")mode=ChatMode::Shout;
    else if(verb=="/me")mode=ChatMode::Action;
    else if(verb=="/do")mode=ChatMode::Description;
    else return false;
    auto start=end==std::string::npos?end:command.find_first_not_of(' ',end);
    if(start==std::string::npos){
        message(id,"Uso: "+verb+" [texto]",0xe6ac6aff);
        return true;
    }
    // Reserved RP commands, only if explicitly enabled. Moderation receives
    // the message body via OnPlayerText (same veto as ordinary chat).
    dispatchChat(id,command.substr(start),mode);
    return true;
}
void World::broadcastLocalChat(unsigned id,const std::string& text){
    distributeChat(id,text,ChatMode::Normal);
}
void World::distributeChat(unsigned id,const std::string& text,ChatMode mode){
    const auto* source=getById(id);
    if(!chatAutoBroadcast_||!source||!validText(text,120)||text.find_first_not_of(' ')==std::string::npos||
       (source->token.empty()&&!source->legacySpawned))return;
    std::string line;
    float radius=static_cast<float>(chatRadius_);
    unsigned base=0xffffff;
    switch(mode){
        case ChatMode::Normal:line=source->name+": "+text;break;
        case ChatMode::Whisper:line=source->name+" susurra: "+text;radius=std::max(1.0f,radius*.25f);base=0xb3d4dc;break;
        case ChatMode::Shout:line=source->name+" grita: "+text;radius*=2.5f;base=0xffe6a3;break;
        case ChatMode::Action:line="* "+source->name+" "+text;base=0xc6a4f1;break;
        case ChatMode::Description:line="* "+text+" (("+source->name+"))";base=0xa6d6f0;break;
    }
    const float range2=radius*radius;
    for(const auto& [peer,target]:players_){
        if(target.dimension!=source->dimension||(target.token.empty()&&!target.legacySpawned))continue;
        const float squared=distanceSquared(source->position,target.position);
        if(squared>range2)continue;
        const unsigned strength=squared<=range2*0.25f?255u:squared<=range2*0.5625f?208u:160u;
        const auto attenuate=[&](unsigned shift){return (((base>>shift)&255u)*strength/255u);};
        const unsigned color=(attenuate(16)<<24)|(attenuate(8)<<16)|(attenuate(0)<<8)|255u;
        message(target.id,line,color);
    }
}

bool World::exitVehicle(unsigned id,bool notify){
    auto* p=getById(id);if(!p||!p->vehicleId)return false;
    auto vehicleId=p->vehicleId;
    if(auto* v=entities_.vehicle(vehicleId)){
        if(v->driver==static_cast<int>(id)){
            v->driver=-1;v->velocity={};v->scriptedVelocity=false;v->lastPositionAt={};
        }
        for(auto& passenger:v->passengers)if(passenger==static_cast<int>(id))passenger=-1;
        if(!v->occupied()){v->vacantSince=Clock::now();v->awaitingRespawn=v->respawnDelay>=0;}
    }
    p->vehicleId=0;p->vehicleSeat=-1;
    if(notify)emit({EventType::ExitVehicle,p->id,p->name,p->position,{},vehicleId});
    return true;
}
bool World::enterVehicle(unsigned id,unsigned vid,bool fromClient,unsigned seat){
    auto* p=getById(id);auto* v=entities_.vehicle(vid);
    if(!p||!v||!p->game.alive||!p->game.controllable||p->vehicleId||seat>=v->seatCount||p->dimension!=v->dimension)return false;
    if(fromClient&&(v->params[3]==1||distanceSquared(p->position,v->position)>25.0f))return false;
    int& occupant=seat==0?v->driver:v->passengers[seat-1];
    if(occupant!=-1)return false;
    p->vehicleId=vid;p->vehicleSeat=static_cast<int>(seat);occupant=static_cast<int>(id);v->awaitingRespawn=false;p->position=v->position;
    if(seat==0)v->lastPositionAt={};
    if(fromClient)emit({EventType::EnterVehicle,p->id,p->name,p->position,{},vid,0,seat>0?1u:0u});
    return true;
}
void World::ejectVehicle(unsigned id){
    // World-driven removal does not invoke script callbacks, avoiding reentry.
    for(auto& [peer,p]:players_)if(p.vehicleId==id)exitVehicle(p.id,false);
}
bool World::respawnVehicle(unsigned id){
    auto* v=entities_.vehicle(id);if(!v)return false;
    ejectVehicle(id);
    v->position=v->spawn;v->angle=v->spawnAngle;v->color1=v->spawnColor1;v->color2=v->spawnColor2;v->health=1000;v->awaitingRespawn=false;
    v->velocity={};v->scriptedVelocity=false;v->lastPositionAt={};v->params.fill(-1);return true;
}
void World::tickVehicles(Clock::time_point now){
    for(const auto& [id,entry]:entities_.vehicles()){
        if(entry.awaitingRespawn&&!entry.occupied()&&entry.respawnDelay>=0&&now-entry.vacantSince>=std::chrono::seconds(entry.respawnDelay)){
            respawnVehicle(id);continue;
        }
        auto* v=entities_.vehicle(id);
        if(!v->scriptedVelocity)continue;
        float dt=std::clamp(std::chrono::duration<float>(now-v->velocityAt).count(),0.0f,0.25f);
        v->velocityAt=now;
        Position next{v->position.x+v->velocity.x*dt,v->position.y+v->velocity.y*dt,v->position.z+v->velocity.z*dt};
        if(!validPosition(next)){v->velocity={};v->scriptedVelocity=false;continue;}
        v->position=next;
        for(auto& [peer,p]:players_)if(p.vehicleId==id)p.position=next;
    }
}
bool World::destroyVehicle(unsigned id){
    if(!entities_.vehicle(id))return false;
    ejectVehicle(id);return entities_.eraseVehicle(id);
}
bool World::setPlayerWorld(unsigned id,unsigned value){
    auto* p=getById(id);if(!p||!validDimension({value,p->dimension.interior}))return false;
    if(p->dimension.world!=value){exitVehicle(id,false);p->dimension.world=value;++p->dimensionRevision;}return true;
}
bool World::setPlayerInterior(unsigned id,unsigned value){
    auto* p=getById(id);if(!p||!validDimension({p->dimension.world,value}))return false;
    if(p->dimension.interior!=value){exitVehicle(id,false);p->dimension.interior=value;++p->dimensionRevision;}return true;
}
bool World::setVehicleWorld(unsigned id,unsigned value){
    auto* v=entities_.vehicle(id);if(!v||!validDimension({value,v->dimension.interior}))return false;
    if(v->dimension.world!=value){ejectVehicle(id);v->dimension.world=value;}return true;
}
bool World::setVehicleInterior(unsigned id,unsigned value){
    auto* v=entities_.vehicle(id);if(!v||!validDimension({v->dimension.world,value}))return false;
    if(v->dimension.interior!=value){ejectVehicle(id);v->dimension.interior=value;}return true;
}
bool World::setObjectWorld(unsigned id,unsigned value){
    auto* o=entities_.object(id);if(!o||!validDimension({value,o->dimension.interior}))return false;
    o->dimension.world=value;return true;
}
bool World::setObjectInterior(unsigned id,unsigned value){
    auto* o=entities_.object(id);if(!o||!validDimension({o->dimension.world,value}))return false;
    o->dimension.interior=value;return true;
}
bool World::setVehiclePosition(unsigned id,Position pos){
    auto* v=entities_.vehicle(id);if(!v||!validPosition(pos))return false;
    v->position=pos;v->velocity={};v->scriptedVelocity=false;v->lastPositionAt={};
    for(auto& [peer,p]:players_)if(p.vehicleId==id)p.position=pos;
    return true;
}
bool World::setObjectPosition(unsigned id,Position pos){
    auto* o=entities_.object(id);if(!o||!validPosition(pos))return false;
    o->position=pos;return true;
}
bool World::setVehicleSeats(unsigned id,unsigned count){
    auto* v=entities_.vehicle(id);if(!v||count<1||count>8||v->occupied())return false;
    v->seatCount=count;return true;
}
bool World::setVehicleVelocity(unsigned id,Position velocity){
    auto* v=entities_.vehicle(id);
    if(!v||!std::isfinite(velocity.x)||!std::isfinite(velocity.y)||!std::isfinite(velocity.z)||
       std::abs(velocity.x)>500||std::abs(velocity.y)>500||std::abs(velocity.z)>500)return false;
    v->velocity=velocity;v->scriptedVelocity=velocity.x!=0||velocity.y!=0||velocity.z!=0;v->velocityAt=Clock::now();return true;
}
bool World::setVehicleParams(unsigned id,const std::array<int,7>& params){
    auto* v=entities_.vehicle(id);
    if(!v||std::any_of(params.begin(),params.end(),[](int value){return value < -1||value>1;}))return false;
    v->params=params;return true;
}
bool World::setVehiclePlate(unsigned id,const std::string& plate){
    auto* v=entities_.vehicle(id);
    if(!v||!validText(plate,32,true))return false;
    v->plate=plate;return true;
}
std::string World::vehicleDetail(unsigned viewer,unsigned id){
    auto* p=getById(viewer);auto* v=entities_.vehicle(id);
    if(!p||!v||p->dimension!=v->dimension||distanceSquared(p->position,v->position)>static_cast<float>(streamDistance_*streamDistance_))return "ME1 ERR NOT_VISIBLE";
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<"ME1 VEHICLE "<<id<<' '<<v->seatCount<<' '<<v->velocity.x<<' '<<v->velocity.y<<' '<<v->velocity.z<<' '<<v->driver;
    for(unsigned i=0;i+1<v->seatCount;++i)s<<' '<<v->passengers[i];
    for(auto param:v->params)s<<' '<<param;
    s<<' '<<hexText(v->plate);return s.str();
}
std::string World::playerExtra(unsigned viewer,unsigned id){
    auto* p=getById(viewer);auto* q=getById(id);
    if(!p||!q||p->dimension!=q->dimension||distanceSquared(p->position,q->position)>static_cast<float>(streamDistance_*streamDistance_))return "ME1 ERR NOT_VISIBLE";
    return "ME1 PLAYEREX "+std::to_string(id)+" "+std::to_string(q->vehicleId)+" "+std::to_string(q->vehicleSeat)+" "+std::to_string(q->game.specialAction);
}
std::string World::view(unsigned id,unsigned cursor)const{
    const auto* me=getById(id);
    if(!me)return "ME1 ERR SESSION";
    constexpr unsigned vehicleBase=257,objectBase=vehicleBase+EntityStore::maxId;
    constexpr std::size_t maxBody=1080;
    std::string body;unsigned last=cursor,count=0;bool more=false;
    auto inRange=[&](Dimension d,Position p){
        return d==me->dimension&&distanceSquared(me->position,p)<=static_cast<float>(streamDistance_*streamDistance_);
    };
    // A cursor is a deterministic key, not an index into mutable arrays.
    // Only append matching entities and never exceed one UDP datagram.
    auto append=[&](unsigned key,const std::string& row){
        if(key<=cursor||more)return;
        if(body.size()+row.size()+1>maxBody||count>=16){more=true;return;}
        body+='\n';body+=row;last=key;++count;
    };
    auto format=[](){std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);return s;};
    std::vector<const Player*> sorted;
    for(const auto& [peer,p]:players_)if(p.id!=id&&inRange(p.dimension,p.position)&&p.id+1>cursor)sorted.push_back(&p);
    std::sort(sorted.begin(),sorted.end(),[](const Player* a,const Player* b){return a->id<b->id;});
    for(auto* p:sorted){
        auto s=format();s<<"P "<<p->id<<' '<<p->name<<' '<<p->position.x<<' '<<p->position.y<<' '<<p->position.z<<' '<<p->vehicleId;append(p->id+1,s.str());
    }
    for(const auto& [vid,v]:entities_.vehicles()){
        if(more)break;
        if(vid+vehicleBase<=cursor||!inRange(v.dimension,v.position))continue;
        auto s=format();s<<"V "<<vid<<' '<<v.model<<' '<<v.position.x<<' '<<v.position.y<<' '<<v.position.z<<' '<<v.angle<<' '<<v.color1<<' '<<v.color2<<' '<<v.driver;
        append(vid+vehicleBase,s.str());
    }
    for(const auto& [oid,o]:entities_.objects()){
        if(more)break;
        if(oid+objectBase<=cursor||!inRange(o.dimension,o.position)||(o.drawDistance>0&&distanceSquared(me->position,o.position)>o.drawDistance*o.drawDistance))continue;
        auto s=format();s<<"O "<<oid<<' '<<o.model<<' '<<o.position.x<<' '<<o.position.y<<' '<<o.position.z<<' '<<o.rotation.x<<' '<<o.rotation.y<<' '<<o.rotation.z;
        append(oid+objectBase,s.str());
    }
    return "ME1 VIEW "+std::to_string(more?last:0)+" "+std::to_string(me->dimension.world)+" "+std::to_string(me->dimension.interior)+" "+std::to_string(count)+body;
}
}
