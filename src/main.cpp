#include "engine/config.hpp"
#include "engine/network.hpp"
#include "engine/protocol.hpp"
#include "engine/module.hpp"
#include "engine/scripting/runtime.hpp"
#include <iostream>
#include <thread>
#include <mutex>
#include <deque>
#include <csignal>
#include <atomic>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <charconv>
namespace {
volatile std::sig_atomic_t interrupted=0;
void onSignal(int){interrupted=1;}
struct Rate {
    unsigned count=0;
    engine::Clock::time_point start;
};
class Server {
    engine::Config config_;
    engine::World world_;
    engine::UdpSocket socket_;
    std::vector<std::unique_ptr<engine::Protocol>> protocols_;
    engine::Module module_;
    engine::TimerManager pawnTimers_,luaTimers_;
    std::unique_ptr<engine::ScriptRuntime> pawn_,lua_;
    std::unordered_map<std::uint32_t,Rate> rates_;
    std::mutex mutex_;
    std::deque<std::string> commands_;
    std::atomic<bool> stopRequested_{false};
    std::uint64_t ticks_=0;
public:
    explicit Server(engine::Config config):config_(std::move(config)),world_(config_.maxPlayers,config_.streamDistance,config_.chatRadius,config_.chatAutoBroadcast,config_.rpChatCommands,config_.physics),socket_(config_.bind,config_.port){
        protocols_.push_back(engine::makeNative(world_,config_.combat));
        if(config_.legacyQueries)protocols_.push_back(engine::makeLegacyQuery(config_,world_));
        if(config_.legacyHandshake)protocols_.push_back(engine::makeLegacyHandshake(config_,world_));
        world_.storage().open(config_.storagePath,config_.storageLibrary);
        module_.load(config_.plugin);
        if(!config_.pawnScript.empty())pawn_=engine::makePawnRuntime(world_,pawnTimers_,config_.mysqlEnabled,config_.mysqlLibrary);
        if(!config_.luaScript.empty())lua_=engine::makeLuaRuntime(world_,luaTimers_,config_.luaLibrary);
        for(const auto& p:protocols_)std::cout<<"[core] Protocol: "<<p->name()<<'\n';
    }
    void command(std::string cmd){
        std::lock_guard<std::mutex> lock(mutex_);
        if(commands_.size()<128)commands_.push_back(std::move(cmd));
    }
    void stop(){stopRequested_=true;}
    bool allow(engine::Peer p,engine::Clock::time_point now){
        auto it=rates_.find(p.ip);
        if(it==rates_.end()){
            if(rates_.size()>=2048)return false;
            it=rates_.emplace(p.ip,Rate{0,now}).first;
        }
        auto& rate=it->second;
        if(now-rate.start>=std::chrono::seconds(1))rate={0,now};
        if(rate.count>=80)return false;
        ++rate.count;return true;
    }
    void prepare(){
        if(pawn_)pawn_->start(config_.pawnScript);
        if(lua_)lua_->start(config_.luaScript);
        world_.setSpawnRequestListener([this](unsigned id){
            // Both configured runtimes get a vote; a failed runtime denies.
            const bool pawnAllowed=!pawn_||pawn_->requestSpawn(id);
            const bool luaAllowed=!lua_||lua_->requestSpawn(id);
            return pawnAllowed&&luaAllowed;
        });
        world_.setLegacyChatListener([this](const engine::PlayerEvent& event){
            const bool command=event.type==engine::EventType::Command;
            const bool pawnResult=pawn_?pawn_->legacyChat(event):!command;
            const bool luaResult=lua_?lua_->legacyChat(event):!command;
            return command?(pawnResult||luaResult):(pawnResult&&luaResult);
        });
        world_.setListener([this](const engine::PlayerEvent& event){
            if(pawn_&&pawn_->running())pawn_->event(event);
            if(lua_&&lua_->running())lua_->event(event);
        });
    }
    void run(unsigned duration){
        std::cout<<"[core] Listening UDP "<<config_.bind<<':'<<config_.port<<" | "<<config_.tickRate<<" Hz\n";
        std::cout<<"[core] Ready. Native gameplay; legacy join/spawn, incoming on-foot position and proximity chat are experimental.\n";
        if(config_.legacyHandshake)std::cout<<"[legacy] Experimental UDP transport enabled; local chat RPC 93 enabled after spawn; no avatar replication.\n";
        if(config_.physics.enabled)std::cout<<"[physics] Authoritative native walking, jump, floor and registered object collision enabled.\n";
        auto started=engine::Clock::now();
        auto next=started, cleanup=started;
        const auto step=std::chrono::microseconds(1000000/config_.tickRate);
        while(!interrupted){
            auto now=engine::Clock::now();
            if(duration&&now-started>=std::chrono::seconds(duration))break;
            world_.expire(now,config_.timeoutSeconds);
            world_.tickVehicles(now);
            world_.tickPhysics(now,static_cast<float>(step.count())/1000000.0f);
            world_.tickStreamer();
            for(auto& p:protocols_)p->tick(now);
            if(now-cleanup>=std::chrono::seconds(1)){
                std::erase_if(rates_,[&](const auto& r){return now-r.second.start>=std::chrono::seconds(5);});
                cleanup=now;
            }
            for(unsigned i=0;i<128;++i){
                auto packet=socket_.receive();if(!packet)break;
                if(packet->data.empty()||!allow(packet->peer,now))continue;
                for(auto& p:protocols_){
                    if(!p->accepts(packet->data))continue;
                    auto out=p->handle(packet->peer,packet->data,now);
                    if(!out.empty())socket_.send(packet->peer,out);
                    break;
                }
            }
            for(auto& p:protocols_)for(auto& output:p->pollOutgoing(now))socket_.send(output.peer,output.data);
            auto runTimers=[&](auto& script,auto& timers){
                if(!script||!script->running())return;
                for(unsigned i=0;i<16;++i){
                    auto ready=timers.due(now,1);
                    if(ready.empty())break;
                    script->timer(ready.front());
                    if(!script->running())break;
                }
            };
            runTimers(pawn_,pawnTimers_);runTimers(lua_,luaTimers_);
            if(pawn_&&pawn_->running())pawn_->poll();
            std::deque<std::string> pending;
            {std::lock_guard<std::mutex> lock(mutex_);pending.swap(commands_);}
            for(const auto& cmd:pending){
                if(cmd=="help")std::cout<<"Commands: help, status, players, entities, quit\n";
                else if(cmd=="status")std::cout<<"[core] Players "<<world_.count()<<'/'<<world_.capacity()<<" | timers "<<(pawnTimers_.size()+luaTimers_.size())<<" | script "<<(pawn_?(pawn_->running()?"Pawn":"Pawn disabled"):"none")<<" | Lua "<<(lua_?(lua_->running()?"running":"disabled"):"none")<<" | tick "<<ticks_<<'\n';
                else if(cmd=="entities")std::cout<<"[world] Vehicles "<<world_.entities().vehicles().size()<<" | Objects "<<world_.entities().objects().size()<<'\n';
                else if(cmd=="players"){
                    for(const auto& [peer,p]:world_.players())std::cout<<p.id<<" "<<p.name<<" ("<<p.position.x<<", "<<p.position.y<<", "<<p.position.z<<")\n";
                    if(!world_.count())std::cout<<"[core] No players\n";
                }
                else if(cmd=="quit")stopRequested_=true;
                else if(!cmd.empty())std::cout<<"[core] Unknown command; use help\n";
            }
            if(stopRequested_)break;
            module_.tick(++ticks_,world_.count());
            next+=step;
            if(next<engine::Clock::now())next=engine::Clock::now()+step;
            std::this_thread::sleep_until(next);
        }
        world_.disconnectAll();
        world_.setListener({});
        world_.setSpawnRequestListener({});
        if(lua_)lua_->stop();
        if(pawn_)pawn_->stop();
        module_.stop();
        std::cout<<"[core] Stopped cleanly. Total ticks: "<<ticks_<<'\n';
    }
};
}
int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    try {
        std::string config="configs/server.cfg";bool console=true,validate=false;unsigned duration=0;
        for(int i=1;i<argc;++i){
            const std::string arg=argv[i];
            if(arg=="--help"){std::cout<<"engine-server [--config FILE] [--no-console] [--duration SECONDS] [--check-config]\n";return 0;}
            if(arg=="--version"){std::cout<<"NEXUS-MP 1.0.0-rc28\n";return 0;}
            if(arg=="--config"&&i+1<argc)config=argv[++i];
            else if(arg=="--no-console")console=false;
            else if(arg=="--check-config")validate=true;
            else if(arg=="--duration"&&i+1<argc){
                std::string s=argv[++i];auto [p,ec]=std::from_chars(s.data(),s.data()+s.size(),duration);
                if(ec!=std::errc{}||p!=s.data()+s.size()||duration==0)throw std::runtime_error("Invalid --duration");
                console=false;
            }else throw std::runtime_error("Invalid argument: "+arg);
        }
        std::cout<<"NEXUS-MP 1.0.0-rc28\n";
        auto settings=engine::Config::load(config);
        if(validate){std::cout<<"[core] Configuration syntax and settings valid (runtime not started).\n";return 0;}
        if(settings.allowRemoteDevelopment&&settings.bind!="127.0.0.1")std::cerr<<"[warning] Development network bind enabled; use an isolated network.\n";
        Server server(std::move(settings));
        server.prepare();
        if(!console){std::signal(SIGINT,onSignal);std::signal(SIGTERM,onSignal);server.run(duration);}
        else{
            std::thread worker([&]{try{server.run(0);}catch(const std::exception& e){std::cerr<<e.what()<<'\n';std::terminate();}});
            std::string line;
            while(std::getline(std::cin,line)){server.command(line);if(line=="quit")break;}
            server.stop();worker.join();
        }
    }catch(const std::exception& e){std::cerr<<"[error] "<<e.what()<<'\n';return 1;}
    return 0;
}
