#pragma once
#include "engine/entities.hpp"
#include <array>
#include <compare>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <optional>
namespace engine {
enum class DynamicKind { Object=1, Pickup=2, Label=3, Checkpoint=4 };
std::optional<DynamicKind> streamerKind(int type);
struct DynamicItem {
    DynamicKind kind=DynamicKind::Object;
    unsigned id=0,model=0, type=0,color=0;
    Position position{},rotation{};
    float streamDistance=300,drawDistance=0,size=1;
    int world=-1,interior=-1,player=-1,priority=0;
    std::string text;
    bool legacy=false;
};
class DynamicStore {
public:
    static constexpr unsigned maxId=1000000,maxItems=8192,maxCheckpoints=512;
    explicit DynamicStore(unsigned objectModelLimit=20000):objectModelLimit_(objectModelLimit){}
    unsigned create(DynamicItem item);
    const DynamicItem* get(unsigned id,DynamicKind kind,bool legacy=false) const;
    bool erase(unsigned id,DynamicKind kind,bool legacy=false);
    void eraseForPlayer(unsigned id);
    bool setPosition(unsigned id,DynamicKind kind,Position p);
    bool setRotation(unsigned id,Position r);
    bool setScope(unsigned id,DynamicKind kind,int world,int interior,int player);
    bool setStreamDistance(unsigned id,DynamicKind kind,float distance);
    bool setLabel(unsigned id,unsigned color,std::string text,bool legacy=false);
    bool visible(const DynamicItem& item,unsigned player,Dimension dim,Position pos)const;
    // Sorted visible IDs; cursor is exclusive. Candidate count is optional
    // instrumentation for deterministic performance/regression tests.
    std::vector<unsigned> visibleIds(unsigned player,Dimension dim,Position pos,
                                      unsigned cursor=0,std::size_t* candidates=nullptr)const;
    unsigned checkpoint(unsigned player,Dimension dim,Position pos)const;
    std::string page(unsigned player,Dimension dim,Position pos,unsigned cursor)const;
    const auto& items()const{return items_;}
private:
    // Each item occupies one center bucket in one radius band. Cell widths
    // exceed the maximum radius of their band, so 3x3 neighbors suffice.
    // Dimension wildcards (-1) are indexed separately, not expanded.
    struct SpatialIndex {
        struct Key {
            int level,x,y,world,interior;
            auto operator<=>(const Key&)const=default;
        };
        static constexpr std::array<float,4> radii{128,512,2048,5000};
        static constexpr std::array<float,4> widths{256,1024,4096,16384};
        static Key key(const DynamicItem& i,bool checkpoint);
        void insert(Key k,unsigned id);
        void erase(Key k,unsigned id)noexcept;
        std::vector<unsigned> query(Dimension dim,Position p,unsigned cursor=0)const;
        std::size_t size()const noexcept;
        std::map<Key,std::set<unsigned>> buckets;
        std::array<unsigned,4> counts{};
    };
    bool replace(unsigned id,DynamicItem next);
    void eraseIndexes(const DynamicItem& item)noexcept;
    std::map<unsigned,DynamicItem> items_;
    SpatialIndex index_,checkpointIndex_;
    unsigned next_=1;
    unsigned objectModelLimit_;
};
}
