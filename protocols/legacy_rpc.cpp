#include "engine/legacy_rpc.hpp"
#include "engine/entities.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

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
class Output {
    std::string bytes_;
    unsigned used_=0;
public:
    void bit(bool value){
        if(used_%8==0)bytes_.push_back(0);
        if(value)bytes_.back()=static_cast<char>(static_cast<unsigned char>(bytes_.back())|(1u<<(7-used_%8)));
        ++used_;
    }
    void field(std::uint32_t value,unsigned width){
        for(unsigned i=width;i>0;--i)bit((value>>(i-1))&1u);
    }
    void little(std::uint32_t value,unsigned bytes){
        for(unsigned i=0;i<bytes;++i)field((value>>(8*i))&255u,8);
    }
    void real(float value){
        static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
        little(std::bit_cast<std::uint32_t>(value),4);
    }
    void compressed(std::uint32_t value){
        // Leading zero bytes are flagged from most significant to least.
        for(unsigned k=4;k>1;--k){
            const bool zero=(value>>(8*(k-1)))==0;
            bit(zero);
            if(!zero){little(value,k);return;}
        }
        bit(value<16);field(value,value<16?4:8);
    }
    void append(const Output& from){
        for(unsigned i=0;i<from.used_;++i)
            bit((static_cast<unsigned char>(from.bytes_[i/8])>>(7-i%8))&1u);
    }
    RpcWire envelope(std::uint8_t id)const{
        Output packet;
        packet.little(20,1);packet.little(id,1);
        packet.compressed(used_);packet.append(*this);
        return {std::move(packet.bytes_),static_cast<std::uint16_t>(packet.used_)};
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
RpcWire makePlayerInit(unsigned playerId,std::string_view hostname,unsigned tickRate,
    const VehicleModelFlags& models){
    if(playerId>65535||hostname.empty()||tickRate<10||tickRate>60)return {};
    // RPC 139 / PlayerInit: bit-level layout, public NetCode/core.hpp
    // interface. Values are NEXUS-MP development policy, not SA-MP defaults.
    Output data;
    data.field(0,4); // zone labels, alternate animations, interior weapons, chat-radius limit
    data.real(0.0f);
    data.bit(false); // stunt bonuses off
    data.real(70.0f);
    data.field(0,3); // interior exits unchanged, LOS unchanged, automatic engine/lights
    data.little(1,4); // one preview class (from the World player)
    data.little(playerId,2);
    data.bit(true); // name tags
    data.little(0,4); // markers disabled until real replication
    data.little(12,1);data.little(0,1); // neutral development time/weather
    data.real(0.008f);
    data.bit(true); // local adapter
    data.little(0,4);data.bit(false); // no death money drop / instagib
    const auto interval=1000u/tickRate;
    for(unsigned i=0;i<3;++i)data.little(interval,4);
    data.little(1,4);data.little(0,4); // multiplier, lag compensation off
    hostname=hostname.substr(0,63);
    data.little(static_cast<std::uint32_t>(hostname.size()),1);
    for(unsigned char c:hostname)data.little(c,1);
    for(auto model:models)data.little(model,1);
    data.little(0,4); // vehicle friendly fire off (32-bit field)
    return data.envelope(139);
}
std::optional<std::uint32_t> parseClassRequest(const Frame& frame){
    if(!frame.reliable()||frame.messageType!=20||frame.payloadBits<16||
       frame.payloadBits>64||frame.payload.size()!=(frame.payloadBits+7u)/8u)return {};
    Bits bits(frame.payload,frame.payloadBits);
    std::uint32_t type,id,count,index;
    if(!bits.read(8,type)||type!=20||!bits.read(8,id)||id!=128||
       !bits.compressed32(count)||(count!=16&&count!=32)||bits.remaining()!=count||
       !bits.le(count/8,index))return {};
    // Preserve all 32 bits: invalid indices must never alias the valid class 0.
    return index;
}
bool SpawnPoint::matches(const Gameplay& game) const{
    return skin==game.spawnSkin&&position.x==game.spawn.x&&position.y==game.spawn.y&&
        position.z==game.spawn.z&&angle==game.spawnAngle;
}
std::optional<SpawnPoint> classSpawnPoint(unsigned classId,const Gameplay& game){
    if(classId!=0||game.spawnSkin>311||!validPosition(game.spawn)||
       !std::isfinite(game.spawnAngle)||game.spawnAngle<0||game.spawnAngle>=360)return {};
    return SpawnPoint{game.spawnSkin,game.spawn,game.spawnAngle};
}
bool parseEmptyRpc(const Frame& frame,std::uint8_t rpcId){
    if((rpcId!=129&&rpcId!=52)||!frame.reliable()||frame.messageType!=20||
       (frame.payloadBits!=24&&frame.payloadBits!=32)||
       frame.payload.size()!=(frame.payloadBits+7u)/8u)return false;
    Bits bits(frame.payload,frame.payloadBits);
    std::uint32_t type,id,count;
    if(!bits.read(8,type)||type!=20||!bits.read(8,id)||id!=rpcId||
       !bits.compressed32(count)||count!=0)return false;
    // A zero-length legacy RPC may end in a second compressed zero. This
    // is an envelope marker, not an eight-bit application payload. Allow
    // precisely the two empty encodings; never ignore arbitrary trailers.
    if(bits.remaining()==0)return true;
    std::uint32_t marker;
    return bits.remaining()==8&&bits.compressed32(marker)&&marker==0&&bits.remaining()==0;
}
RpcWire makeSpawnResponse(bool allowed){
    // Public RPC 129 response carries one little-endian uint32 (0 or 1).
    Output data;data.little(allowed?1:0,4);
    return data.envelope(129);
}
std::optional<Position> parseOnFootPosition(const Frame& frame){
    // Public incoming packet 207 layout (Pawn.RakNet OnFootSync documentation).
    // Six key bytes, three position floats, four quaternion floats, four
    // state bytes, six vector floats, then three uint16 fields.
    constexpr std::size_t bytes=69;
    if(frame.messageType!=207||frame.payloadBits!=bytes*8||frame.payload.size()!=bytes||
       static_cast<unsigned char>(frame.payload[0])!=207)return std::nullopt;
    auto real=[&](std::size_t at){
        std::uint32_t raw=0;
        for(unsigned i=0;i<4;++i)
            raw|=std::uint32_t(static_cast<unsigned char>(frame.payload[at+i]))<<(8*i);
        return std::bit_cast<float>(raw);
    };
    const Position pos{real(7),real(11),real(15)};
    if(!validPosition(pos))return std::nullopt;
    float norm=0;
    for(std::size_t i=19;i<35;i+=4){
        const auto v=real(i);
        if(!std::isfinite(v)||std::abs(v)>1.1f)return std::nullopt;
        norm+=v*v;
    }
    if(norm<0.5f||norm>1.5f)return std::nullopt;
    if(static_cast<unsigned char>(frame.payload[35])>100||
       static_cast<unsigned char>(frame.payload[36])>100)return std::nullopt;
    // Even unused float fields must be finite and within the World bounds.
    for(std::size_t i=39;i<63;i+=4){
        const auto v=real(i);
        if(!std::isfinite(v)||std::abs(v)>20000)return std::nullopt;
    }
    return pos;
}
std::optional<TextRequest> parseTextRequest(const Frame& frame){
    if(!frame.reliable()||frame.messageType!=20||frame.payloadBits<16||
       frame.payloadBits>1100||frame.payload.size()!=(frame.payloadBits+7u)/8u)return {};
    Bits bits(frame.payload,frame.payloadBits);
    std::uint32_t kind,id,count,length;
    if(!bits.read(8,kind)||kind!=20||!bits.read(8,id)||(id!=101&&id!=50)||
       !bits.compressed32(count)||count!=bits.remaining()||count%8||
       !bits.le(id==101?1:4,length)||!length||length>120||
       bits.remaining()!=length*8)return {};
    std::string text; text.reserve(length);
    for(unsigned i=0;i<length;++i){
        std::uint32_t ch;if(!bits.read(8,ch))return {};
        text.push_back(static_cast<char>(ch));
    }
    if(!validText(text,120)||text.find_first_not_of(' ')==std::string::npos||(id==50&&text.front()!='/'))return {};
    return TextRequest{std::move(text),id==50};
}
RpcWire makeClientMessage(std::string_view text,unsigned color){
    if(text.empty()||text.size()>144)return {};
    Output data;
    data.little(color,4);
    data.little(static_cast<std::uint32_t>(text.size()),4);
    for(unsigned char ch:text)data.little(ch,1);
    return data.envelope(93);
}
RpcWire makeClassPreview(unsigned classId,const Gameplay& game){
    // RPC 128 response, public NetCode/class.hpp, 0.3.7 variant (no DL field).
    // Refuse classes other than the single demo class and incompatible skins.
    const bool allowed=classSpawnPoint(classId,game).has_value();
    Output data;
    data.little(allowed?1:0,1);
    data.little(255,1); // no team
    data.little(allowed?game.spawnSkin:0,4);
    data.little(0,1); // reserved
    const auto pos=allowed?game.spawn:Position{};
    data.real(pos.x);data.real(pos.y);data.real(pos.z);
    data.real(allowed?game.spawnAngle:0.0f);
    for(unsigned i=0;i<6;++i)data.little(0,4); // no weapons granted in preview
    return data.envelope(128);
}

}
