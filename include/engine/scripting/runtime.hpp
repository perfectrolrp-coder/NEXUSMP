#pragma once
#include "engine/world.hpp"
#include "engine/timers.hpp"
#include <memory>
namespace engine {
class ScriptRuntime{
public:
    virtual ~ScriptRuntime()=default;
    virtual void start(const std::string& script)=0;
    virtual void event(const PlayerEvent& event)=0;
    virtual bool requestSpawn(unsigned playerId)=0;
    // Text: true allows default broadcast. Command: true means handled.
    virtual bool legacyChat(const PlayerEvent& event)=0;
    virtual void timer(const TimerFired& timer)=0;
    virtual void poll(){}
    virtual void stop()=0;
    virtual bool running()const=0;
    virtual const char* name()const=0;
};
std::unique_ptr<ScriptRuntime> makePawnRuntime(World& world,TimerManager& timers,bool sql=false,const std::string& library={});
std::unique_ptr<ScriptRuntime> makeLuaRuntime(World& world,TimerManager& timers,const std::string& library);
}
