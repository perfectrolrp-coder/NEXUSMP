#include "engine/scene.hpp"
#include <algorithm>
#include <iomanip>
#include <locale>
#include <sstream>
namespace engine {
bool SceneCache::usable(const Snapshot& s,const Player& p,Clock::time_point now)const{
    return s.generation==p.generation&&s.revision==p.dimensionRevision&&
        s.dimension==p.dimension&&now-s.created<lifetime;
}
void SceneCache::tick(Clock::time_point now){
    std::erase_if(snapshots_,[&](const auto& entry){
        auto* p=world_.getById(entry.first);
        return !p||!usable(entry.second,*p,now);
    });
}
bool SceneCache::capture(const Player& me,Snapshot& s)const{
    std::size_t bytes=0;
    s.pages.emplace_back();
    auto append=[&](const std::string& row){
        if(row.size()+1>maxBody||bytes+row.size()+1>maxBytes)return false;
        bytes+=row.size()+1;
        if(s.pages.back().body.size()+row.size()+1>maxBody||s.pages.back().count>=16)
            s.pages.emplace_back();
        auto& p=s.pages.back();p.body+='\n';p.body+=row;
        ++p.count;++s.total;return true;
    };
    auto format=[](){std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(9);return out;};
    auto pos=[](auto& out,Position p){out<<' '<<p.x<<' '<<p.y<<' '<<p.z;};
    auto inRange=[&](Dimension d,Position p){
        const auto range=world_.streamDistance();
        return d==me.dimension&&distanceSquared(me.position,p)<=static_cast<float>(range*range);
    };
    std::vector<const Player*> players;
    for(const auto& [peer,p]:world_.players())if((!p.token.empty()||p.legacySpawned)&&inRange(p.dimension,p.position))players.push_back(&p);
    std::sort(players.begin(),players.end(),[](const Player* a,const Player* b){return a->id<b->id;});
    for(auto* p:players){
        const auto& g=p->game;
        auto out=format();out<<"P "<<p->id<<' '<<p->generation<<' '<<p->name;pos(out,p->position);
        out<<' '<<g.angle<<' '<<g.skin<<' '<<g.health<<' '<<g.armour<<' '<<g.color<<' '<<g.alive<<' '<<g.controllable
           <<' '<<g.weapon<<' '<<p->vehicleId<<' '<<p->vehicleSeat<<' '<<g.specialAction;
        if(!append(out.str()))return false;
    }
    for(const auto& [id,v]:world_.entities().vehicles()){
        if(!inRange(v.dimension,v.position))continue;
        auto out=format();out<<"V "<<id<<' '<<v.model;pos(out,v.position);
        out<<' '<<v.angle<<' '<<v.color1<<' '<<v.color2<<' '<<v.health<<' '<<v.siren<<' '<<v.seatCount;
        pos(out,v.velocity);out<<' '<<v.driver;
        for(auto p:v.passengers)out<<' '<<p;
        for(auto p:v.params)out<<' '<<p;
        out<<' '<<hexText(v.plate);
        if(!append(out.str()))return false;
    }
    for(const auto& [id,o]:world_.entities().objects()){
        if(!inRange(o.dimension,o.position)||(o.drawDistance>0&&distanceSquared(me.position,o.position)>o.drawDistance*o.drawDistance))continue;
        auto out=format();out<<"O "<<id<<' '<<o.model;pos(out,o.position);pos(out,o.rotation);out<<' '<<o.drawDistance;
        if(!append(out.str()))return false;
    }
    for(auto id:world_.dynamic().visibleIds(me.id,me.dimension,me.position)){
        const auto& d=world_.dynamic().items().at(id);
        auto out=format();out<<"D "<<id<<' '<<static_cast<int>(d.kind)<<' '<<d.model<<' '<<d.type<<' '<<d.color;
        pos(out,d.position);pos(out,d.rotation);
        out<<' '<<d.drawDistance<<' '<<d.size<<' '<<d.priority<<' '<<d.legacy<<' '<<hexText(d.text);
        if(!append(out.str()))return false;
    }
    return true;
}
std::string SceneCache::page(Player& p,std::uint64_t serial,unsigned index,Clock::time_point now){
    if(!serial){
        if(index)return "ME1 ERR BAD_CURSOR";
        if(p.lastSceneCapture&&now-*p.lastSceneCapture<cooldown)return "ME1 ERR SCENE_RATE";
        // Failed large captures are also rate limited. Prune before reserving.
        p.lastSceneCapture=now;tick(now);
        if(!snapshots_.contains(p.id)&&snapshots_.size()>=maxSnapshots)return "ME1 ERR SCENE_BUSY";
        if(!next_)return "ME1 ERR SCENE_BUSY";
        Snapshot pending;
        pending.generation=p.generation;pending.revision=p.dimensionRevision;pending.dimension=p.dimension;pending.created=now;
        if(!capture(p,pending))return "ME1 ERR SCENE_TOO_LARGE";
        pending.serial=next_++;serial=pending.serial;
        snapshots_.insert_or_assign(p.id,std::move(pending));
    }
    auto it=snapshots_.find(p.id);
    if(it==snapshots_.end()||it->second.serial!=serial||!usable(it->second,p,now))return "ME1 ERR SCENE_STALE";
    const auto& s=it->second;
    if(index>=s.pages.size())return "ME1 ERR BAD_CURSOR";
    const auto& page=s.pages[index];
    return "ME1 SCENE "+std::to_string(serial)+" "+std::to_string(index)+" "+
        std::to_string(index+1<s.pages.size()?index+1:0)+" "+
        std::to_string(s.dimension.world)+" "+std::to_string(s.dimension.interior)+" "+
        std::to_string(s.total)+" "+std::to_string(page.count)+page.body;
}
std::string SceneCache::end(Player& p,std::uint64_t serial,Clock::time_point now){
    auto it=snapshots_.find(p.id);
    if(it==snapshots_.end()||it->second.serial!=serial||!usable(it->second,p,now))return "ME1 ERR SCENE_STALE";
    snapshots_.erase(it);return "ME1 OK";
}
}
