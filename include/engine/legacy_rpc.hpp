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
// SA-MP sends a 32-bit class index; some compatible peers use 16 bits.
std::optional<std::uint32_t> parseClassRequest(const Frame& frame);
// Snapshot of the one supported class; an authorization cannot outlive a
// changed spawn configuration. No weapons are granted by this adapter.
struct SpawnPoint {
    unsigned skin;
    Position position;
    float angle;
    bool matches(const Gameplay& game) const;
};
std::optional<SpawnPoint> classSpawnPoint(unsigned classId,const Gameplay& game);
// RPC 129/52: empty application payload, with optional legacy zero marker.
bool parseEmptyRpc(const Frame& frame,std::uint8_t rpcId);
RpcWire makeSpawnResponse(bool allowed);
// Client-to-server packet 207: exact uncompressed on-foot layout. Only
// position is returned; health, armour, weapons and actions are not trusted.
std::optional<Position> parseOnFootPosition(const Frame& frame);
// Client chat (101: uint8 length) / command (50: uint32 length).
struct TextRequest {std::string text;bool command;};
std::optional<TextRequest> parseTextRequest(const Frame& frame);
// Server RPC 93, maximum 144 bytes per message. No client-side player
// identity is necessary (peer replication is not yet supported).
RpcWire makeClientMessage(std::string_view text,unsigned color);
// A single experimental class derived from the existing World/Script spawn state.
RpcWire makeClassPreview(unsigned classId,const Gameplay& game);
}
