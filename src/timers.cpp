#include "engine/timers.hpp"
#include <algorithm>
namespace engine {
uint32_t TimerManager::add(std::string callback,unsigned ms,bool repeat,Clock::time_point now,std::vector<TimerArg> args){
    if(callback.empty()||callback.size()>64||ms<25||ms>86400000||timers_.size()>=128||args.size()>16)return 0;
    if(!std::all_of(callback.begin(),callback.end(),[](unsigned char c){return(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';}))return 0;
    while(!next_||timers_.contains(next_))++next_;
    uint32_t id=next_++;auto interval=std::chrono::milliseconds(ms);
    timers_.emplace(id,Timer{std::move(callback),interval,repeat,now+interval,std::move(args)});
    return id;
}
bool TimerManager::cancel(uint32_t id){return timers_.erase(id)>0;}
std::vector<TimerFired> TimerManager::due(Clock::time_point now,unsigned limit){
    // Select by deadline (then ID), avoiding starvation from very short repeaters.
    std::vector<uint32_t> ready;
    for(const auto& [id,t]:timers_)if(t.due<=now)ready.push_back(id);
    std::sort(ready.begin(),ready.end(),[&](uint32_t a,uint32_t b){
        const auto& x=timers_.at(a);const auto& y=timers_.at(b);
        return x.due==y.due?a<b:x.due<y.due;
    });
    std::vector<TimerFired> result;
    for(auto id:ready){
        if(result.size()>=limit)break;
        auto it=timers_.find(id);
        result.push_back({id,it->second.callback,it->second.args});
        if(it->second.repeat)it->second.due=now+it->second.interval;
        else timers_.erase(it);
    }
    return result;
}
void TimerManager::clear(){timers_.clear();}
}
