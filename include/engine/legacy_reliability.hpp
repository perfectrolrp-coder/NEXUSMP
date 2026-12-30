#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace engine::legacy {
// Bounded frame metadata and transient payload; never log raw payloads.
struct Frame {
    std::uint16_t sequence;
    std::uint16_t payloadBits;
    std::uint8_t reliability;
    std::optional<std::uint8_t> messageType;
    std::string payload;
    bool reliable() const { return reliability >= 8 && reliability <= 10; }
};
struct AckRange { std::uint16_t first,last; };
struct Datagram {
    std::vector<Frame> frames;
    unsigned ackRanges = 0;
    std::vector<AckRange> acknowledgements;
    bool acknowledges(std::uint16_t sequence) const;
};
// Reject malformed/oversized and fragmented datagrams atomically.
std::optional<Datagram> parseDatagram(std::string_view input);
// ACK-only server datagram for unique reliable sequence numbers.
std::string makeAcknowledgements(const Datagram& datagram);
std::string makeReliableFrame(std::uint16_t sequence,std::string_view payload);
}
