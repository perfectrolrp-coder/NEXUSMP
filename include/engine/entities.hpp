#pragma once
#include "engine/events.hpp"
#include <map>
#include <array>
#include <string>
#include <chrono>
namespace engine {
struct Dimension {
    unsigned world=0,interior=0;
    bool operator==(const Dimension&) const=default;
};
struct Vehicle {
    unsigned id,model;
    Position position;
    float angle;
    int color1,color2;
    Dimension dimension{};
    int driver=-1;
    Position spawn{};
    float spawnAngle=0,health=1000;
    int spawnColor1=0,spawnColor2=0,respawnDelay=-1;
    bool siren=false,awaitingRespawn=false;
    std::chrono::steady_clock::time_point vacantSince{};
    // Explicit seat configuration; only seat 0 drives the vehicle.
    unsigned seatCount=4;
    std::array<int,7> passengers{-1,-1,-1,-1,-1,-1,-1};
    std::array<int,7> params{-1,-1,-1,-1,-1,-1,-1};
    std::string plate{};
    Position velocity{};
    bool scriptedVelocity=false;
    std::chrono::steady_clock::time_point velocityAt{},lastPositionAt{};
    bool occupied()const{
        if(driver>=0)return true;
        for(int id:passengers)if(id>=0)return true;
        return false;
    }
};
struct Object {
    unsigned id,model;
    Position position,rotation;
    float drawDistance=0;
    Dimension dimension{};
};
bool validPosition(Position position);
bool validRotation(Position rotation);
bool validDimension(Dimension dimension);
float distanceSquared(Position a,Position b);
class EntityStore {
public:
    static constexpr unsigned maxVehicles=512,maxObjects=4096,maxId=1000000;
    unsigned createVehicle(unsigned model,Position position,float angle,int c1,int c2,int respawnDelay=-1,bool siren=false);
    unsigned createObject(unsigned model,Position position,Position rotation,float drawDistance=0);
    bool eraseVehicle(unsigned id);
    bool eraseObject(unsigned id);
    Vehicle* vehicle(unsigned id);
    Object* object(unsigned id);
    const auto& vehicles() const{return vehicles_;}
    const auto& objects() const{return objects_;}
private:
    unsigned nextVehicle_=1,nextObject_=1;
    std::map<unsigned,Vehicle> vehicles_;
    std::map<unsigned,Object> objects_;
};
}
