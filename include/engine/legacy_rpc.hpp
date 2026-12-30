#pragma once
#include "engine/legacy_reliability.hpp"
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
}
