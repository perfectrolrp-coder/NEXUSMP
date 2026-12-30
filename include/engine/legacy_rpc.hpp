#pragma once
#include "engine/legacy_reliability.hpp"
#include "engine/gameplay.hpp"
#include <array>
#include <optional>
#include <string>

namespace engine::legacy {
// Application compatibility admission, NOT account authentication.
struct JoinRequest {
    std::string name;
    std::uint32_t version;
};
// Accept only a complete, reliable RPC 25 for the experimental 0.3.7 adapter.
// Sensitive client serial/version strings are validated transiently, not retained.
std::optional<JoinRequest> parseJoin(const Frame& frame,std::uint32_t joinToken);

struct RpcWire {
    std::string bytes;
    std::uint16_t bits=0;
};
// Public protocol model range, no vehicle geometry or assets.
using VehicleModelFlags=std::array<std::uint8_t,212>;
RpcWire makePlayerInit(unsigned playerId,std::string_view hostname,unsigned tickRate,
    const VehicleModelFlags& models);
std::optional<std::uint16_t> parseClassRequest(const Frame& frame);
// A single experimental class derived from the existing World/Script spawn
// state. No spawn authorization, weapons or synchronization in this stage.
RpcWire makeClassPreview(unsigned classId,const Gameplay& game);
}
