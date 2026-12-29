#include "engine/entities.hpp"
#include <cmath>
namespace engine {
bool validPosition(Position p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<=20000&&std::abs(p.y)<=20000&&std::abs(p.z)<=20000;
}
bool validRotation(Position p){
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<=360&&std::abs(p.y)<=360&&std::abs(p.z)<=360;
}
bool validDimension(Dimension d){return d.world<=1000000&&d.interior<=255;}
float distanceSquared(Position a,Position b){float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z;}
unsigned EntityStore::createVehicle(unsigned model,Position p,float angle,int c1,int c2,int respawnDelay,bool siren){
    if(!model||model>65535||!validPosition(p)||!std::isfinite(angle)||std::abs(angle)>360||c1< -1||c1>255||c2< -1||c2>255||respawnDelay< -1||respawnDelay>86400||vehicles_.size()>=maxVehicles||nextVehicle_>maxId)return 0;
    auto id=nextVehicle_++;Vehicle v{id,model,p,angle,c1,c2,{},-1};v.spawn=p;v.spawnAngle=angle;v.spawnColor1=c1;v.spawnColor2=c2;v.respawnDelay=respawnDelay;v.siren=siren;vehicles_.emplace(id,v);return id;
}
unsigned EntityStore::createObject(unsigned model,Position p,Position r,float drawDistance){
    if(!model||model>65535||!validPosition(p)||!validRotation(r)||!std::isfinite(drawDistance)||drawDistance<0||drawDistance>20000||objects_.size()>=maxObjects||nextObject_>maxId)return 0;
    auto id=nextObject_++;objects_.emplace(id,Object{id,model,p,r,drawDistance,{}});return id;
}
Vehicle* EntityStore::vehicle(unsigned id){auto it=vehicles_.find(id);return it==vehicles_.end()?nullptr:&it->second;}
Object* EntityStore::object(unsigned id){auto it=objects_.find(id);return it==objects_.end()?nullptr:&it->second;}
bool EntityStore::eraseVehicle(unsigned id){return vehicles_.erase(id)!=0;}
bool EntityStore::eraseObject(unsigned id){return objects_.erase(id)!=0;}
}
