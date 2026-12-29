#include "engine/network.hpp"
#include <array>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
using NativeSocket=SOCKET;
static constexpr NativeSocket invalid=INVALID_SOCKET;
static void closeSocket(NativeSocket s){closesocket(s);}
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
using NativeSocket=int;
static constexpr NativeSocket invalid=-1;
static void closeSocket(NativeSocket s){close(s);}
#endif
namespace engine {
UdpSocket::UdpSocket(const std::string& bind,std::uint16_t port) {
#ifdef _WIN32
    WSADATA data{}; if(WSAStartup(MAKEWORD(2,2),&data)!=0) throw std::runtime_error("WSAStartup failed");
#endif
    NativeSocket s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    auto fail=[&](const char* reason){
        if(s!=invalid) closeSocket(s);
#ifdef _WIN32
        WSACleanup();
#endif
        throw std::runtime_error(reason);
    };
    if(s==invalid) fail("Cannot create UDP socket");
    sockaddr_in addr{}; addr.sin_family=AF_INET; addr.sin_port=htons(port);
    if(inet_pton(AF_INET,bind.c_str(),&addr.sin_addr)!=1) fail("Invalid IPv4 bind address");
    if(::bind(s,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))!=0) fail("Cannot bind UDP socket");
#ifdef _WIN32
    u_long mode=1; if(ioctlsocket(s,FIONBIO,&mode)!=0) fail("Cannot set nonblocking socket");
#else
    int flags=fcntl(s,F_GETFL,0); if(flags<0||fcntl(s,F_SETFL,flags|O_NONBLOCK)<0) fail("Cannot set nonblocking socket");
#endif
    handle_=static_cast<std::uintptr_t>(s);
}
UdpSocket::~UdpSocket(){
    closeSocket(static_cast<NativeSocket>(handle_));
#ifdef _WIN32
    WSACleanup();
#endif
}
std::optional<Datagram> UdpSocket::receive(){
    std::array<char,1233> bytes{}; sockaddr_in addr{};
#ifdef _WIN32
    int len=sizeof(addr);
#else
    socklen_t len=sizeof(addr);
#endif
    auto n=recvfrom(static_cast<NativeSocket>(handle_),bytes.data(),static_cast<int>(bytes.size()),0,reinterpret_cast<sockaddr*>(&addr),&len);
    if(n<0) return std::nullopt;
    if(n==0||n>1232) return Datagram{};
    return Datagram{{addr.sin_addr.s_addr,ntohs(addr.sin_port)},std::string(bytes.data(),static_cast<std::size_t>(n))};
}
bool UdpSocket::send(Peer peer,std::string_view data){
    if(data.empty()||data.size()>1232) return false;
    sockaddr_in addr{}; addr.sin_family=AF_INET; addr.sin_addr.s_addr=peer.ip; addr.sin_port=htons(peer.port);
    auto n=sendto(static_cast<NativeSocket>(handle_),data.data(),static_cast<int>(data.size()),0,reinterpret_cast<sockaddr*>(&addr),sizeof(addr));
    return n>=0 && static_cast<std::size_t>(n)==data.size();
}
}
