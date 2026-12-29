#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <optional>
#include <string_view>
namespace engine {
struct Peer {
    std::uint32_t ip=0; std::uint16_t port=0;
    bool operator==(const Peer&) const = default;
};
struct PeerHash {
    std::size_t operator()(Peer p) const noexcept {
        return std::hash<std::uint32_t>{}(p.ip) ^ (std::hash<std::uint16_t>{}(p.port)<<1);
    }
};
struct Datagram { Peer peer; std::string data; };
class UdpSocket {
public:
    UdpSocket(const std::string& address,std::uint16_t port);
    ~UdpSocket();
    UdpSocket(const UdpSocket&)=delete;
    UdpSocket& operator=(const UdpSocket&)=delete;
    std::optional<Datagram> receive();
    bool send(Peer peer,std::string_view data);
private:
    std::uintptr_t handle_;
};
}
