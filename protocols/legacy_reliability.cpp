#include "engine/legacy_reliability.hpp"
#include <algorithm>
#include <cstddef>
#include <utility>

namespace engine::legacy {
namespace {
// Interface layout: legacy RakNet bitstream (high bit first, little-endian
// aligned scalar bytes). Independent bounded reader/writer for this subset.
constexpr std::size_t maxDatagram = 1231;
constexpr unsigned maxFrames = 32;
constexpr unsigned maxAckRanges = 32;
constexpr unsigned maxAckSpan = 1024;
class Reader {
    std::string_view bytes_;
    std::size_t pos_ = 0;
public:
    explicit Reader(std::string_view bytes):bytes_(bytes){}
    std::size_t remaining() const { return bytes_.size()*8-pos_; }
    bool bits(unsigned count,unsigned& value){
        if(count>16||count>remaining())return false;
        value=0;
        for(unsigned i=0;i<count;++i,++pos_){
            unsigned c=static_cast<unsigned char>(bytes_[pos_/8]);
            value=(value<<1)|((c>>(7-pos_%8))&1u);
        }
        return true;
    }
    bool le16(unsigned& value){
        unsigned low,high;
        if(!bits(8,low)||!bits(8,high))return false;
        value=low|(high<<8);
        return true;
    }
    bool compact16(unsigned& value){
        unsigned zeroHigh,shortLow;
        if(!bits(1,zeroHigh))return false;
        if(!zeroHigh)return le16(value);
        if(!bits(1,shortLow))return false;
        return bits(shortLow?4:8,value);
    }
    bool payload(unsigned bitCount,std::optional<std::uint8_t>& id,std::string& data){
        auto padding=(8-pos_%8)%8;
        if(padding>remaining())return false;
        pos_+=padding;
        auto size=(static_cast<std::size_t>(bitCount)+7)/8;
        if(size==0||size>remaining()/8)return false;
        data=std::string(bytes_.substr(pos_/8,size));
        if(bitCount>=8)id=static_cast<std::uint8_t>(bytes_[pos_/8]);
        pos_+=size*8;
        return true;
    }
};
class Writer {
    std::string bytes_;
    std::size_t pos_=0;
public:
    void bits(unsigned count,unsigned value){
        for(unsigned i=count;i>0;--i,++pos_){
            if(pos_%8==0)bytes_.push_back(0);
            unsigned c=static_cast<unsigned char>(bytes_.back());
            c|=((value>>(i-1))&1u)<<(7-pos_%8);
            bytes_.back()=static_cast<char>(c);
        }
    }
    void le16(unsigned value){bits(8,value&255);bits(8,value>>8);}
    void compact16(unsigned value){
        if(value>255){bits(1,0);le16(value);return;}
        bits(1,1);
        if(value>15){bits(1,0);bits(8,value);return;}
        bits(1,1);bits(4,value);
    }
    void aligned(std::string_view data){
        while(pos_%8)bits(1,0);
        bytes_.append(data);pos_+=data.size()*8;
    }
    std::string finish(){return std::move(bytes_);}
};
}
std::optional<Datagram> parseDatagram(std::string_view input){
    if(input.empty()||input.size()>maxDatagram)return std::nullopt;
    Reader reader(input);
    Datagram result;
    unsigned flag;
    if(!reader.bits(1,flag))return std::nullopt;
    if(flag){
        if(!reader.compact16(result.ackRanges)||result.ackRanges==0||
            result.ackRanges>maxAckRanges)return std::nullopt;
        unsigned total=0;
        for(unsigned i=0;i<result.ackRanges;++i){
            unsigned single,first,last;
            if(!reader.bits(1,single)||!reader.le16(first))return std::nullopt;
            if(single)last=first;
            else if(!reader.le16(last))return std::nullopt;
            if(last<first||last-first>=maxAckSpan)return std::nullopt;
            total+=last-first+1;
            if(total>maxAckSpan)return std::nullopt;
            result.acknowledgements.push_back({static_cast<std::uint16_t>(first),static_cast<std::uint16_t>(last)});
        }
    }
    // After the range list, at most seven trailing bits can be byte padding.
    while(reader.remaining()>=16){
        if(result.frames.size()>=maxFrames)return std::nullopt;
        unsigned number,reliability,fragment,bits;
        if(!reader.le16(number)||!reader.bits(4,reliability))return std::nullopt;
        if(reliability<6||reliability>10)return std::nullopt;
        if(reliability==7||reliability==9||reliability==10){
            unsigned channel,index;
            if(!reader.bits(5,channel)||!reader.le16(index))return std::nullopt;
        }
        if(!reader.bits(1,fragment)||fragment!=0)return std::nullopt;
        if(!reader.compact16(bits)||bits==0||bits>maxDatagram*8)return std::nullopt;
        Frame frame{static_cast<std::uint16_t>(number),static_cast<std::uint16_t>(bits),
                    static_cast<std::uint8_t>(reliability),std::nullopt,{}};
        if(!reader.payload(bits,frame.messageType,frame.payload))return std::nullopt;
        result.frames.push_back(frame);
    }
    if(reader.remaining()>7||(result.frames.empty()&&result.ackRanges==0))return std::nullopt;
    return result;
}
bool Datagram::acknowledges(std::uint16_t sequence) const{
    for(auto range:acknowledgements)if(sequence>=range.first&&sequence<=range.last)return true;
    return false;
}
std::string makeReliableFrame(std::uint16_t sequence,std::string_view payload){
    if(payload.empty()||payload.size()>512)return {};
    Writer writer;writer.bits(1,0);writer.le16(sequence);writer.bits(4,8);writer.bits(1,0);
    writer.compact16(static_cast<unsigned>(payload.size()*8));writer.aligned(payload);
    return writer.finish();
}
std::string makeReliableOrderedFrame(std::uint16_t sequence,std::string_view payload,
    std::uint16_t payloadBits,std::uint8_t channel,std::uint16_t order){
    if(!payloadBits||payload.size()>512||payload.size()!=(payloadBits+7u)/8u||channel>31)return {};
    // The bitstream has no semantic data in its final unused low bits.
    const auto unused=(8-payloadBits%8)%8;
    if(unused&&(static_cast<unsigned char>(payload.back())&((1u<<unused)-1)))return {};
    Writer writer;writer.bits(1,0);writer.le16(sequence);writer.bits(4,9);
    writer.bits(5,channel);writer.le16(order);writer.bits(1,0);
    writer.compact16(payloadBits);writer.aligned(payload);
    return writer.finish();
}
std::string makeAcknowledgements(const Datagram& datagram){
    std::vector<unsigned> ids;
    for(auto frame:datagram.frames)if(frame.reliable())ids.push_back(frame.sequence);
    if(ids.empty())return {};
    std::sort(ids.begin(),ids.end());
    ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    if(ids.size()>maxFrames)return {};
    Writer writer;
    writer.bits(1,1);writer.compact16(static_cast<unsigned>(ids.size()));
    for(auto id:ids){writer.bits(1,1);writer.le16(id);}
    return writer.finish();
}
}
