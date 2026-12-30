#pragma once
#include "engine/config.hpp"
#include "engine/world.hpp"
#include <memory>
#include <string>
#include <string_view>
#include <vector>
namespace engine {
class Protocol {
public:
    virtual ~Protocol()=default;
    virtual const char* name() const=0;
    virtual bool accepts(std::string_view packet) const=0;
    virtual std::string handle(Peer peer,std::string_view packet,Clock::time_point now)=0;
    virtual void tick(Clock::time_point){}
    virtual std::vector<Datagram> pollOutgoing(Clock::time_point){return {};}
};
std::unique_ptr<Protocol> makeNative(World& world,bool combat=false);
std::unique_ptr<Protocol> makeLegacyHandshake(std::uint16_t port,bool auth=false);
std::unique_ptr<Protocol> makeLegacyQuery(const Config& config,World& world);
}
