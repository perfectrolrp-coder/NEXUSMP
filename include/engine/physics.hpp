#pragma once
#include "engine/events.hpp"
#include "engine/timers.hpp"
#include <map>
namespace engine {
// Explicit server-side upright bounds for original/authorized model IDs.
// Off by default so legacy and existing native diagnostic scripts are unchanged.
struct CollisionModel {float halfX=0,halfY=0,height=0;};
struct PhysicsSettings {
    bool enabled=false;
    float floorZ=0;
    std::map<unsigned,CollisionModel> models;
};
struct MotionInput {
    float x=0,y=0,verticalVelocity=0;
    bool jumpHeld=false,jumpPending=false,grounded=false;
    Clock::time_point expires{};
};
}
