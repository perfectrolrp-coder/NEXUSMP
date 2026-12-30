#include "engine/legacy_rpc.hpp"
#include <algorithm>

namespace engine::legacy {
namespace {
// Public legacy RPC interface: RakNet numeric RPC 20, compressed uint32
// payload length, and open.mp NetCode PlayerConnect RPC 25. Independent
// bounded reader; no dependency on either implementation.
class Bits {
    std::string_view data_;
    std::size_t end_,pos_=0;
public:
    Bits(std::string_view data,std::size_t count):data_(data),end_(count){}
    std::size_t remaining() const{return end_-pos_;}
    bool read(unsigned count,std::uint32_t& out){
        if(count>32||count>remaining())return false;
        out=0;
        for(unsigned i=0;i<count;++i,++pos_)
            out=(out<<1)|((static_cast<unsigned char>(data_[pos_/8])>>(7-pos_%8))&1u);
        return true;
    }
    bool le(unsigned bytes,std::uint32_t& out){
        out=0;
        for(unsigned i=0;i<bytes;++i){
            std::uint32_t value;
            if(!read(8,value))return false;
            out|=value<<(i*8);
        }
        return true;
    }
    bool compressed32(std::uint32_t& out){
        for(unsigned bytes=4;bytes>1;--bytes){
            std::uint32_t zero;
            if(!read(1,zero))return false;
            if(!zero)return le(bytes,out);
        }
        std::uint32_t nibble;
        return read(1,nibble)&&read(nibble?4:8,out);
    }
    bool string8(std::string& out,unsigned max){
        std::uint32_t n;
        if(!read(8,n)||!n||n>max||n*8>remaining())return false;
        out.clear();out.reserve(n);
        for(unsigned i=0;i<n;++i){
            std::uint32_t b;
            if(!read(8,b))return false;
            out.push_back(static_cast<char>(b));
        }
        return true;
    }
};
bool validName(std::string_view name){
    constexpr std::string_view punctuation="_[]()$@.=";
    return name.size()>=3&&name.size()<=24&&
        std::all_of(name.begin(),name.end(),[&](char c){
            return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||
                punctuation.find(c)!=std::string_view::npos;
        });
}
bool validSerial(std::string_view serial){
    // The legacy field encodes a hex integer multiplied by 1001. Checking
    // divisibility with a small accumulator avoids big-int allocation and
    // retaining any identifying value. It is NOT an identity check.
    unsigned rem=0;bool nonzero=false;
    for(char c:serial){
        unsigned digit;
        if(c>='0'&&c<='9')digit=unsigned(c-'0');
        else if(c>='A'&&c<='F')digit=unsigned(c-'A'+10);
        else if(c>='a'&&c<='f')digit=unsigned(c-'a'+10);
        else return false;
        nonzero|=digit!=0;
        rem=(rem*16+digit)%1001;
    }
    return nonzero&&rem==0;
}
}
std::optional<JoinRequest> parseJoin(const Frame& frame,std::uint32_t joinToken){
    if(!joinToken||!frame.reliable()||frame.messageType!=20||
       frame.payloadBits<16||frame.payloadBits>1200||
       frame.payload.size()!=(frame.payloadBits+7u)/8u)return {};
    Bits bits(frame.payload,frame.payloadBits);
    std::uint32_t type,id,count;
    if(!bits.read(8,type)||type!=20||!bits.read(8,id)||id!=25||
       !bits.compressed32(count)||count!=bits.remaining()||count%8)return {};
    std::uint32_t version,modded,challenge;
    std::string name,serial,versionName;
    if(!bits.le(4,version)||version!=4057||!bits.read(8,modded)||
       !bits.string8(name,24)||!validName(name)||!bits.le(4,challenge)||
       challenge!=(joinToken^version)||!bits.string8(serial,53)||!validSerial(serial)||
       !bits.string8(versionName,24)||
       !std::all_of(versionName.begin(),versionName.end(),[](unsigned char c){return c>=32&&c<=126;}))return {};
    // Some compatible clients append one uint32 extension. It is not trusted
    // as evidence of which client is running.
    if(bits.remaining()==32){std::uint32_t extension;if(!bits.le(4,extension))return {};}
    if(bits.remaining())return {};
    return JoinRequest{std::move(name),version};
}
}
