#pragma once
#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <variant>
namespace engine {
using Clock=std::chrono::steady_clock;
using TimerArg=std::variant<std::int32_t,std::string>;
struct TimerFired {uint32_t id;std::string callback; std::vector<TimerArg> args;};
class TimerManager {
public:
    // Returns 0 on invalid request or exhausted capacity.
    uint32_t add(std::string callback,unsigned intervalMs,bool repeat,Clock::time_point now,std::vector<TimerArg> args={});
    bool cancel(uint32_t id);
    std::vector<TimerFired> due(Clock::time_point now,unsigned limit=16);
    void clear();
    std::size_t size() const {return timers_.size();}
private:
    struct Timer {std::string callback; std::chrono::milliseconds interval; bool repeat; Clock::time_point due;std::vector<TimerArg> args;};
    std::map<uint32_t,Timer> timers_;
    uint32_t next_=1;
};
}
