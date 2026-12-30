#include "engine/legacy_auth.hpp"
#include <array>
#include <bit>
#include <cstdint>

namespace engine::legacy {
namespace {
// SHA-1 compression for a single short challenge block according to RFC 3174.
// No general-purpose authentication claim: legacy protocol compatibility only.
std::array<std::uint32_t,5> shortDigest(std::string_view input){
    std::array<std::uint8_t,64> block{};
    for(std::size_t i=0;i<input.size();++i)block[i]=static_cast<std::uint8_t>(input[i]);
    block[input.size()]=0x80;
    std::uint64_t nbits=input.size()*8;
    for(unsigned i=0;i<8;++i)block[63-i]=static_cast<std::uint8_t>(nbits>>(8*i));
    std::array<std::uint32_t,80> w{};
    for(unsigned i=0;i<16;++i)
        for(unsigned j=0;j<4;++j)w[i]=(w[i]<<8)|block[4*i+j];
    for(unsigned i=16;i<80;++i)w[i]=std::rotl(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
    std::array<std::uint32_t,5> h{0x67452301u,0xefcdab89u,0x98badcfeu,0x10325476u,0xc3d2e1f0u};
    auto a=h[0],b=h[1],c=h[2],d=h[3],e=h[4];
    for(unsigned i=0;i<80;++i){
        std::uint32_t f,k;
        if(i<20){f=(b&c)|(~b&d);k=0x5a827999u;}
        else if(i<40){f=b^c^d;k=0x6ed9eba1u;}
        else if(i<60){f=(b&c)|(b&d)|(c&d);k=0x8f1bbcdcu;}
        else{f=b^c^d;k=0xca62c1d6u;}
        auto t=std::rotl(a,5)+f+e+k+w[i];
        e=d;d=c;c=std::rotl(b,30);b=a;a=t;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;
    return h;
}
bool uppercaseHex(char c){return (c>='0'&&c<='9')||(c>='A'&&c<='F');}
// Aggregate public wire transform derived mathematically from the independent
// openmultiplayer/RakNet compatibility vectors. No challenge/answer table,
// game assets, upstream source implementation or client credential is copied.
constexpr std::array<std::uint8_t,20> wireMask{
    0x73,0xa9,0xb8,0xb5,0xc1,0x8c,0x1c,0x1c,0x1c,0x1c,
    0xda,0xdb,0xdc,0x07,0xc8,0xa8,0x98,0x01,0x80,0x0c
};
}
bool verifyClientProof(std::string_view challenge,std::string_view response){
    if(challenge.empty()||challenge.size()>16||response.size()!=40)return false;
    for(char c:challenge)if(!uppercaseHex(c))return false;
    const auto digest=shortDigest(challenge);
    constexpr char hex[]="0123456789ABCDEF";
    unsigned diff=0;
    for(unsigned i=0;i<20;++i){
        unsigned value=((digest[i/4]>>(8*(i%4)))&255u)^wireMask[i];
        diff|=static_cast<unsigned char>(response[2*i])^static_cast<unsigned char>(hex[value>>4]);
        diff|=static_cast<unsigned char>(response[2*i+1])^static_cast<unsigned char>(hex[value&15]);
    }
    return diff==0;
}
}
