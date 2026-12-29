#pragma once
#include "engine/world.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace engine {
// Immutable, bounded scene pages, scoped to one authenticated player generation.
// Uses the same single-threaded world ownership as the protocol.
class SceneCache {
public:
    static constexpr std::size_t maxSnapshots=32,maxBytes=1024*1024,maxBody=1050;
    static constexpr auto lifetime=std::chrono::seconds(30);
    static constexpr auto cooldown=std::chrono::seconds(1);
    explicit SceneCache(World& world):world_(world){}
    std::string page(Player& player,std::uint64_t serial,unsigned index,Clock::time_point now);
    std::string end(Player& player,std::uint64_t serial,Clock::time_point now);
    void tick(Clock::time_point now);
private:
    struct Page {std::string body;unsigned count=0;};
    struct Snapshot {
        std::uint64_t serial=0,generation=0,revision=0;
        Dimension dimension{};
        Clock::time_point created{};
        unsigned total=0;
        std::vector<Page> pages;
    };
    World& world_;
    std::map<unsigned,Snapshot> snapshots_;
    std::uint64_t next_=1;
    bool usable(const Snapshot& s,const Player& p,Clock::time_point now)const;
    bool capture(const Player& viewer,Snapshot& s)const;
};
}
