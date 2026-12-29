#include "engine/world.hpp"
#include <stdexcept>
#include <iostream>
#include <limits>
#include <sstream>
using namespace engine;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){
    try{
        EntityStore e;
        check(e.createVehicle(0,{},0,0,0)==0,"zero model");
        check(e.createObject(1,{}, {0,0,std::numeric_limits<float>::infinity()})==0,"bad rotation");
        for(unsigned i=1;i<=EntityStore::maxVehicles;++i)check(e.createVehicle(1,{},0,0,0)==i,"vehicle capacity");
        check(e.createVehicle(1,{},0,0,0)==0,"vehicle overflow");
        check(e.eraseVehicle(1)&&!e.eraseVehicle(1),"vehicle removal");
        check(e.createVehicle(1,{},0,0,0)==EntityStore::maxVehicles+1,"vehicle id reuse");
        for(unsigned i=1;i<=EntityStore::maxObjects;++i)check(e.createObject(1,{},{})==i,"object capacity");
        check(e.createObject(1,{},{})==0,"object overflow");
        check(e.eraseObject(1)&&e.createObject(1,{},{})==EntityStore::maxObjects+1,"object id reuse");
        World w(2,50);
        Peer peer{1,1},other{2,2};
        auto* p=w.join(peer,"One","s",Clock::now());auto* q=w.join(other,"Two","t",Clock::now());
        check(p&&q,"join");
        auto v=w.entities().createVehicle(400,{},0,0,0);
        check(w.enterVehicle(p->id,v,true),"enter");
        check(!w.enterVehicle(q->id,v,true),"occupied");
        check(w.setPlayerWorld(p->id,9)&&p->vehicleId==0&&w.entities().vehicle(v)->driver==-1,"world eject");
        check(w.setPlayerWorld(p->id,0)&&w.enterVehicle(p->id,v,true),"reenter");
        check(w.setVehicleInterior(v,1)&&p->vehicleId==0&&w.entities().vehicle(v)->driver==-1,"vehicle eject");
        check(!w.enterVehicle(p->id,v,true),"interior mismatch");
        check(w.setVehicleInterior(v,0)&&w.enterVehicle(p->id,v,true),"reenter same dimension");
        check(w.setPosition(p->id,{12,0,0},false)&&p->vehicleId==0,"script teleport ejects");
        check(w.setPosition(p->id,{},false)&&w.enterVehicle(p->id,v,true),"reenter after teleport");
        check(w.destroyVehicle(v)&&p->vehicleId==0&&!w.entities().vehicle(v),"destruction ejects");
        check(!w.setPlayerInterior(p->id,256)&&!w.setPlayerWorld(p->id,1000001),"dimension bounds");
        auto respawn=w.entities().createVehicle(400,{},45,1,2,1,false);
        check(w.enterVehicle(p->id,respawn,false)&&w.setPosition(p->id,{10,0,0},true)&&w.exitVehicle(p->id), "vehicle moved and empty");
        auto* rv=w.entities().vehicle(respawn);
        check(rv&&rv->position.x==10&&rv->awaitingRespawn,"vehicle waiting for respawn");
        w.tickVehicles(Clock::now()+std::chrono::seconds(2));
        check(rv->position.x==0&&rv->angle==45&&rv->health==1000&&!rv->awaitingRespawn,"vehicle respawn after vacancy");
        // Passenger occupancy never allows a second writer or premature respawn.
        auto multi=w.entities().createVehicle(400,{},0,0,0,0);
        check(w.setVehicleSeats(multi,2), "seat configure");
        check(w.enterVehicle(p->id,multi,false,0)&&w.enterVehicle(q->id,multi,false,1),"driver plus passenger");
        check(p->vehicleSeat==0&&q->vehicleSeat==1&&!w.setVehicleSeats(multi,1),"occupied seats immutable");
        check(!w.setPosition(q->id,{7,0,0},true),"passenger cannot move vehicle");
        check(w.setPosition(p->id,{7,0,0},true)&&q->position.x==7,"passenger follows driver");
        check(w.exitVehicle(p->id)&&q->vehicleSeat==1,"driver exit keeps passenger");
        w.tickVehicles(Clock::now()+std::chrono::seconds(1));
        check(w.entities().vehicle(multi)->position.x==7,"no respawn with passenger");
        check(w.setVehicleInterior(multi,2)&&q->vehicleId==0&&q->vehicleSeat==-1,"all occupants ejected on dimension change");
        auto* mv=w.entities().vehicle(multi);
        check(mv&&!mv->occupied(),"occupancy cleared");
        check(w.setVehicleParams(multi,{1,1,0,1,0,0,0})&&!w.setVehicleParams(multi,{1,1,0,2,0,0,0})&&mv->params[3]==1,"params validated atomically");
        check(w.respawnVehicle(multi)&&mv->params[3]==-1,"respawn normalizes parameters");
        check(w.setVehicleVelocity(multi,{10,0,0}),"script velocity");
        w.tickVehicles(Clock::now()+std::chrono::milliseconds(200));
        check(mv->position.x>=1.9f&&mv->position.x<=2.5f,"bounded kinematics");
        check(!w.setVehicleVelocity(multi,{std::numeric_limits<float>::quiet_NaN(),0,0}),"reject invalid velocity");
        check(w.giveWeapon(p->id,22,4)&&w.giveWeapon(p->id,23,3),"replace same slot");
        unsigned weapon=99,ammo=99;
        check(w.getWeaponData(p->id,2,weapon,ammo)&&weapon==23&&ammo==3&&p->game.weapon==23,"weapon slot consistency");
        check(!w.getWeaponData(p->id,13,weapon,ammo)&&weapon==23&&ammo==3,"invalid slot leaves output unchanged");
        auto staleTick=Clock::now()-std::chrono::milliseconds(500);
        check(w.gameText(p->id,"clock",1000,3),"create timed text");
        auto remaining=w.gameTextPage(p->id,staleTick);
        std::istringstream gt(remaining);std::string proto,kind;unsigned serial=0,ms=0;
        check(bool(gt>>proto>>kind>>serial>>ms)&&proto=="ME1"&&kind=="GTEXT"&&serial==1&&ms<=1000&&ms>0,"GameText stale tick cannot extend duration");
        DynamicStore ds;DynamicItem item;item.model=1000;
        item.position.x=std::numeric_limits<float>::quiet_NaN();
        check(!ds.create(item),"dynamic NaN");
        item.position={};item.world=1000001;check(!ds.create(item),"dynamic world bound");
        item.world=-1;item.player=256;check(!ds.create(item),"dynamic player bound");
        item.player=-1;item.streamDistance=10;const auto a=ds.create(item);
        check(a==1&&ds.get(a,DynamicKind::Object)&&!ds.get(a,DynamicKind::Pickup),"dynamic kind");
        check(ds.visible(*ds.get(a,DynamicKind::Object),1,{}, {10,0,0}),"radius edge");
        check(!ds.visible(*ds.get(a,DynamicKind::Object),1,{}, {10.01f,0,0}),"radius outside");
        item.kind=DynamicKind::Checkpoint;item.size=2;item.player=1;
        auto b=ds.create(item);item.priority=10;auto c=ds.create(item);
        check(ds.checkpoint(1,{}, {})==c&&!ds.checkpoint(0,{}, {}),"checkpoint priority/player");
        ds.eraseForPlayer(1);check(!ds.get(b,DynamicKind::Checkpoint)&&!ds.get(c,DynamicKind::Checkpoint)&&ds.get(a,DynamicKind::Object),"private item cleanup");
        item.player=-1;
        for(unsigned i=0;i<DynamicStore::maxCheckpoints;++i)check(ds.create(item)>0,"checkpoint capacity");
        check(!ds.create(item),"checkpoint overflow");
        item.kind=DynamicKind::Object;
        for(unsigned i=1+DynamicStore::maxCheckpoints;i<DynamicStore::maxItems;++i)check(ds.create(item)>0,"dynamic capacity");
        check(!ds.create(item),"dynamic overflow");
        check(ds.erase(a,DynamicKind::Object)&&!ds.erase(a,DynamicKind::Object)&&ds.create(item)>DynamicStore::maxItems,"monotonic dynamic IDs");
        std::cout<<"PASS: pool caps, monotonic IDs, validation, occupant consistency, dimension isolation and ejection.\n";
        return 0;
    }catch(const std::exception& ex){std::cerr<<ex.what()<<'\n';return 1;}
}
