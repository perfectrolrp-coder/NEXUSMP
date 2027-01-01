#include "engine/streamer.hpp"
#include "engine/world.hpp"
#include <cmath>
#include <sstream>
#include <locale>
#include <iomanip>
#include <utility>
#include <algorithm>
#include <type_traits>
namespace engine {
std::optional<DynamicKind> streamerKind(int type){
    switch(type){
        case 0:return DynamicKind::Object;
        case 1:return DynamicKind::Pickup;
        case 2:return DynamicKind::Checkpoint;
        case 5:return DynamicKind::Label;
        default:return {};
    }
}
namespace {
bool scopeValid(int world,int interior,int player){
    return world>=-1&&world<=1000000&&interior>=-1&&interior<=255&&player>=-1&&player<256;
}
bool distanceValid(float distance){
    return std::isfinite(distance)&&distance>0&&distance<=5000;
}
int cellCoordinate(float value,float width){
    // Use floor, not truncation, to index negative positions correctly.
    return static_cast<int>(std::floor(static_cast<double>(value)/width));
}
}
DynamicStore::SpatialIndex::Key DynamicStore::SpatialIndex::key(const DynamicItem& i,bool checkpoint){
    const auto radius=checkpoint?std::min(i.size,i.streamDistance):i.streamDistance;
    int level=0;
    while(level+1<static_cast<int>(radii.size())&&radius>radii[level])++level;
    return {level,cellCoordinate(i.position.x,widths[level]),cellCoordinate(i.position.y,widths[level]),i.world,i.interior};
}
void DynamicStore::SpatialIndex::insert(Key k,unsigned id){
    auto [it,created]=buckets.try_emplace(k);
    try{
        if(it->second.insert(id).second)++counts[k.level];
    }catch(...){
        if(created&&it->second.empty())buckets.erase(it);
        throw;
    }
}
void DynamicStore::SpatialIndex::erase(Key k,unsigned id)noexcept{
    auto it=buckets.find(k);
    if(it==buckets.end())return;
    if(it->second.erase(id))--counts[k.level];
    if(it->second.empty())buckets.erase(it);
}
std::size_t DynamicStore::SpatialIndex::size()const noexcept{
    std::size_t total=0;for(auto n:counts)total+=n;return total;
}
std::vector<unsigned> DynamicStore::SpatialIndex::query(Dimension dim,Position p,unsigned cursor)const{
    std::vector<unsigned> ids;
    if(!validPosition(p)||!validDimension(dim))return ids;
    for(int level=0;level<static_cast<int>(widths.size());++level){
        if(!counts[level])continue;
        const auto x=cellCoordinate(p.x,widths[level]),y=cellCoordinate(p.y,widths[level]);
        for(int w:{-1,static_cast<int>(dim.world)})for(int i:{-1,static_cast<int>(dim.interior)})
            for(int dx=-1;dx<=1;++dx)for(int dy=-1;dy<=1;++dy){
                auto bucket=buckets.find({level,x+dx,y+dy,w,i});
                if(bucket==buckets.end())continue;
                const auto& entries=bucket->second;
                ids.insert(ids.end(),entries.upper_bound(cursor),entries.end());
            }
    }
    std::sort(ids.begin(),ids.end());return ids;
}
unsigned DynamicStore::create(DynamicItem i){
    if(next_==65535)++next_;
    if((i.legacy&&next_>65534)||
       (i.kind!=DynamicKind::Object&&i.kind!=DynamicKind::Pickup&&i.kind!=DynamicKind::Label&&i.kind!=DynamicKind::Checkpoint)||
       (i.kind==DynamicKind::Checkpoint&&checkpointIndex_.size()>=maxCheckpoints)||items_.size()>=maxItems||next_>maxId||!validPosition(i.position)||!validRotation(i.rotation)||
       !distanceValid(i.streamDistance)||
       !std::isfinite(i.drawDistance)||i.drawDistance<0||i.drawDistance>5000||
       !std::isfinite(i.size)||i.size<=0||i.size>500||
       !scopeValid(i.world,i.interior,i.player)||
       i.text.size()>144||i.text.find('\0')!=std::string::npos||(i.kind==DynamicKind::Object&&(!i.model||i.model>objectModelLimit_))||
       (i.kind==DynamicKind::Pickup&&(!i.model||i.model>20000||i.type>255)))return 0;
    i.id=next_;const auto id=i.id;
    const bool cp=i.kind==DynamicKind::Checkpoint;
    auto [it,inserted]=items_.emplace(id,std::move(i));
    if(!inserted)return 0;
    const auto key=SpatialIndex::key(it->second,false);
    try{
        index_.insert(key,id);
        if(cp)checkpointIndex_.insert(SpatialIndex::key(it->second,true),id);
    }catch(...){index_.erase(key,id);items_.erase(it);throw;}
    ++next_;return id;
}
const DynamicItem* DynamicStore::get(unsigned id,DynamicKind kind,bool legacy)const{
    auto it=items_.find(id);return it==items_.end()||(it->second.kind!=kind||it->second.legacy!=legacy)?nullptr:&it->second;
}
void DynamicStore::eraseIndexes(const DynamicItem& i)noexcept{
    index_.erase(SpatialIndex::key(i,false),i.id);
    if(i.kind==DynamicKind::Checkpoint)checkpointIndex_.erase(SpatialIndex::key(i,true),i.id);
}
bool DynamicStore::erase(unsigned id,DynamicKind kind,bool legacy){
    if(!get(id,kind,legacy))return false;
    auto it=items_.find(id);eraseIndexes(it->second);items_.erase(it);return true;
}
void DynamicStore::eraseForPlayer(unsigned id){
    if(id>=256)return;
    for(auto it=items_.begin();it!=items_.end();){
        if(it->second.player==static_cast<int>(id)){eraseIndexes(it->second);it=items_.erase(it);}
        else ++it;
    }
}
bool DynamicStore::replace(unsigned id,DynamicItem next){
    // Insert changed memberships before dropping old ones; rollback on allocation
    // failure, and only commit the nonthrowing entity move after index success.
    static_assert(std::is_nothrow_move_assignable_v<DynamicItem>);
    auto it=items_.find(id);if(it==items_.end())return false;
    const auto& old=it->second;
    const auto oldKey=SpatialIndex::key(old,false),newKey=SpatialIndex::key(next,false);
    const bool cp=old.kind==DynamicKind::Checkpoint;
    const auto oldCP=SpatialIndex::key(old,true),newCP=SpatialIndex::key(next,true);
    const bool change=oldKey!=newKey,changeCP=cp&&oldCP!=newCP;
    if(change)index_.insert(newKey,id);
    try{if(changeCP)checkpointIndex_.insert(newCP,id);}
    catch(...){if(change)index_.erase(newKey,id);throw;}
    if(change)index_.erase(oldKey,id);
    if(changeCP)checkpointIndex_.erase(oldCP,id);
    it->second=std::move(next);return true;
}
bool DynamicStore::setPosition(unsigned id,DynamicKind kind,Position p){
    auto* i=get(id,kind);if(!i||!validPosition(p))return false;
    auto next=*i;next.position=p;return replace(id,std::move(next));
}
bool DynamicStore::setRotation(unsigned id,Position r){
    if(!get(id,DynamicKind::Object)||!validRotation(r))return false;
    items_.at(id).rotation=r;return true;
}
bool DynamicStore::setScope(unsigned id,DynamicKind kind,int world,int interior,int player){
    auto* i=get(id,kind);if(!i||!scopeValid(world,interior,player))return false;
    auto next=*i;next.world=world;next.interior=interior;next.player=player;return replace(id,std::move(next));
}
bool DynamicStore::setStreamDistance(unsigned id,DynamicKind kind,float distance){
    auto* i=get(id,kind);if(!i||!distanceValid(distance))return false;
    auto next=*i;next.streamDistance=distance;return replace(id,std::move(next));
}
bool DynamicStore::setLabel(unsigned id,unsigned color,std::string text,bool legacy){
    if(!get(id,DynamicKind::Label,legacy)||text.size()>144||text.find('\0')!=std::string::npos)return false;
    auto& i=items_.at(id);i.text=std::move(text);i.color=color;return true;
}
bool DynamicStore::visible(const DynamicItem& i,unsigned p,Dimension dim,Position pos)const{
    return (i.world<0||static_cast<unsigned>(i.world)==dim.world)&&
        (i.interior<0||static_cast<unsigned>(i.interior)==dim.interior)&&
        (i.player<0||static_cast<unsigned>(i.player)==p)&&
        distanceSquared(i.position,pos)<=i.streamDistance*i.streamDistance;
}
std::vector<unsigned> DynamicStore::visibleIds(unsigned p,Dimension dim,Position pos,unsigned cursor,std::size_t* candidates)const{
    auto ids=index_.query(dim,pos,cursor);
    if(candidates)*candidates=ids.size();
    std::erase_if(ids,[&](unsigned id){return !visible(items_.at(id),p,dim,pos);});
    return ids;
}
unsigned DynamicStore::checkpoint(unsigned p,Dimension dim,Position pos)const{
    const DynamicItem* best=nullptr;float distance=0;
    for(auto id:checkpointIndex_.query(dim,pos)){
        const auto& i=items_.at(id);
        if(!visible(i,p,dim,pos))continue;
        float d=distanceSquared(i.position,pos);
        if(d>i.size*i.size)continue;
        if(!best||i.priority>best->priority||(i.priority==best->priority&&d<distance)){best=&i;distance=d;}
    }
    return best?best->id:0;
}
std::string DynamicStore::page(unsigned p,Dimension dim,Position pos,unsigned cursor)const{
    std::string body;unsigned next=0,last=cursor;
    for(auto id:visibleIds(p,dim,pos,cursor)){
        const auto& i=items_.at(id);
        std::ostringstream row;row.imbue(std::locale::classic());row<<std::setprecision(8);
        row<<" | "<<i.id<<' '<<static_cast<int>(i.kind)<<' '<<i.model<<' '<<i.type<<' '<<i.color<<' '
           <<i.position.x<<' '<<i.position.y<<' '<<i.position.z<<' '<<i.rotation.x<<' '<<i.rotation.y<<' '<<i.rotation.z<<' '
           <<i.drawDistance<<' '<<i.size<<' '<<i.priority<<' ';
        if(i.text.empty())row<<'-';else for(unsigned char ch:i.text)row<<std::hex<<std::setw(2)<<std::setfill('0')<<static_cast<unsigned>(ch);
        auto s=row.str();if(body.size()+s.size()>1100){next=last;break;}body+=s;last=id;
    }
    return "ME1 DYNAMIC "+std::to_string(next)+body;
}
void World::tickStreamer(){
    tickLegacyCheckpoints();
    // Snapshot IDs because callbacks may mutate entity state.
    std::vector<unsigned> ids;for(const auto& entry:players_)ids.push_back(entry.second.id);
    for(auto id:ids){auto* p=getById(id);if(!p)continue;
        const unsigned current=p->game.alive?dynamic_.checkpoint(id,p->dimension,p->position):0,old=p->dynamicCheckpoint;
        if(current==old)continue;
        p->dynamicCheckpoint=0;
        if(old)emit({EventType::LeaveDynamicCP,id,p->name,p->position,"",old});
        p=getById(id);if(!p||!p->game.alive)continue;
        const unsigned after=dynamic_.checkpoint(id,p->dimension,p->position);
        p->dynamicCheckpoint=after;
        if(after)emit({EventType::EnterDynamicCP,id,p->name,p->position,"",after});
    }
}
bool World::collectDynamicPickup(unsigned id,unsigned item,Clock::time_point now){
    auto* p=getById(id);auto* i=dynamic_.get(item,DynamicKind::Pickup);
    if(!i)i=dynamic_.get(item,DynamicKind::Pickup,true);
    if(!p||!i||!p->game.alive||!p->game.controllable||!dynamic_.visible(*i,id,p->dimension,p->position)||distanceSquared(i->position,p->position)>9||
        now<p->nextPickup)return false;
    p->nextPickup=now+std::chrono::seconds(1);
    emit({i->legacy?EventType::StaticPickup:EventType::DynamicPickup,id,p->name,p->position,"",item});return true;
}
}
