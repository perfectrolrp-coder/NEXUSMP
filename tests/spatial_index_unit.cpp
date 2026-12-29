#include "engine/streamer.hpp"
#include "engine/world.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string_view>
#include <utility>
using namespace engine;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::vector<unsigned> brute(const DynamicStore& s,unsigned player,Dimension d,Position p,unsigned cursor=0){
    std::vector<unsigned> ids;
    for(const auto& [id,item]:s.items())if(id>cursor&&s.visible(item,player,d,p))ids.push_back(id);
    return ids;
}
unsigned bruteCheckpoint(const DynamicStore& s,unsigned player,Dimension d,Position p){
    const DynamicItem* best=nullptr;float distance=0;
    for(const auto& [id,i]:s.items()){
        if(i.kind!=DynamicKind::Checkpoint||!s.visible(i,player,d,p))continue;
        const auto ds=distanceSquared(i.position,p);
        if(ds>i.size*i.size)continue;
        if(!best||i.priority>best->priority||(i.priority==best->priority&&ds<distance)){best=&i;distance=ds;}
    }
    return best?best->id:0;
}
void verify(const DynamicStore& s,unsigned player,Dimension d,Position p,unsigned cursor=0){
    check(s.visibleIds(player,d,p,cursor)==brute(s,player,d,p,cursor),"indexed visibility differs from brute force");
    check(s.checkpoint(player,d,p)==bruteCheckpoint(s,player,d,p),"indexed checkpoint differs from brute force");
}
void verifyPages(const DynamicStore& s,unsigned player,Dimension d,Position p){
    std::vector<unsigned> seen;unsigned cursor=0;
    for(unsigned k=0;k<DynamicStore::maxItems;++k){
        const auto page=s.page(player,d,p,cursor);check(page.size()<=1200,"oversized page");
        check(page.starts_with("ME1 DYNAMIC "),"page header");
        auto b=std::string_view(page).substr(12);unsigned next=0;
        auto [stop,err]=std::from_chars(b.data(),b.data()+b.size(),next);
        check(err==std::errc{},"cursor parse");
        while(stop<b.data()+b.size()){
            check(std::string_view(stop,b.data()+b.size()-stop).starts_with(" | "),"row separator");
            stop+=3;unsigned id=0;
            auto [after,error]=std::from_chars(stop,b.data()+b.size(),id);
            check(error==std::errc{}&&id>cursor&&(seen.empty()||id>seen.back()),"nonmonotonic page IDs");
            seen.push_back(id);
            auto remaining=std::string_view(after,b.data()+b.size()-after);
            auto split=remaining.find(" | ");stop=split==std::string_view::npos?b.data()+b.size():after+split;
        }
        if(!next){check(seen==brute(s,player,d,p),"pagination omitted or duplicated item");return;}
        check(next>cursor&&!seen.empty()&&next==seen.back(),"bad page cursor");cursor=next;
    }
    throw std::runtime_error("page traversal did not terminate");
}
int main(){
    try{
        // Deliberately distributed 8192-item scene: at most 16 candidates for
        // a local query, independently of timing and host performance.
        DynamicStore sparse;DynamicItem obj;obj.model=1000;obj.streamDistance=120;
        for(unsigned n=0;n<DynamicStore::maxItems;++n){
            obj.position={-20000.0f+400.0f*static_cast<float>(n%101),-20000.0f+400.0f*static_cast<float>(n/101),0};
            check(sparse.create(obj)>0,"sparse create");
        }
        std::size_t candidates=0;
        auto visible=sparse.visibleIds(0,{}, {},0,&candidates);
        check(visible.size()==1&&visible==brute(sparse,0,{},{}),"sparse result");
        check(candidates<=16,"spatial index failed to prune sparse scene");
        std::cout<<"SPARSE "<<candidates<<"/"<<sparse.items().size()<<" candidates; "<<visible.size()<<" visible\n";
        // Dense/wildcard scenes must remain correct (including pagination),
        // even though candidate reduction is intentionally not guaranteed.
        DynamicStore dense;
        for(unsigned n=0;n<200;++n){
            obj.position={static_cast<float>(n%5),0,0};obj.world=n%3==0?42:-1;obj.player=n%7==0?1:-1;
            check(dense.create(obj)>0,"dense create");
        }
        verifyPages(dense,0,{},{});verifyPages(dense,1,{42,0},{});
        DynamicStore changes;obj.world=-1;obj.player=-1;obj.position={-8000,0,0};
        auto id=changes.create(obj);check(id&&changes.visibleIds(0,{},{}).empty(),"far object");
        check(changes.setPosition(id,DynamicKind::Object,{-256,0,0})&&changes.visibleIds(0,{},{}).empty(),"short radius move");
        check(changes.setStreamDistance(id,DynamicKind::Object,512)&&changes.visibleIds(0,{},{}).size()==1,"radius band increase");
        check(changes.setScope(id,DynamicKind::Object,42,7,3)&&changes.visibleIds(0,{},{}).empty(),"scope move");
        verify(changes,3,{42,7},{});
        check(changes.visibleIds(3,{42,7},{}).size()==1&&changes.visibleIds(2,{42,7},{}).empty(),"private scope");
        check(!changes.setScope(id,DynamicKind::Object,1000001,7,3)&&!changes.setStreamDistance(id,DynamicKind::Object,std::numeric_limits<float>::infinity())&&
            !changes.setPosition(id,DynamicKind::Object,{std::numeric_limits<float>::quiet_NaN(),0,0}),"invalid mutation accepted");
        check(changes.get(id,DynamicKind::Object)->world==42&&changes.get(id,DynamicKind::Object)->streamDistance==512,"invalid mutation changed item");
        changes.eraseForPlayer(3);check(changes.items().empty()&&changes.visibleIds(3,{42,7},{}).empty(),"private removal left ghost");
        DynamicItem cp;cp.kind=DynamicKind::Checkpoint;cp.position={0,0,0};cp.size=5;cp.streamDistance=5000;
        const auto first=changes.create(cp),second=changes.create(cp);
        check(first&&second&&changes.checkpoint(0,{},{})==first,"checkpoint tie lowest id");
        cp.priority=1;const auto third=changes.create(cp);check(changes.checkpoint(0,{},{})==third,"checkpoint priority");
        check(changes.setPosition(third,DynamicKind::Checkpoint,{-8000,0,0})&&changes.checkpoint(0,{},{})==first,"checkpoint old bucket");
        check(changes.setScope(first,DynamicKind::Checkpoint,5,-1,-1)&&changes.checkpoint(0,{},{})==second,"checkpoint scope");
        check(changes.erase(second,DynamicKind::Checkpoint)&&changes.checkpoint(0,{},{})==0,"checkpoint deletion");
        verify(changes,0,{5,0},{});
        DynamicItem legacy;legacy.kind=DynamicKind::Label;legacy.legacy=true;legacy.text="label";const auto legacyId=changes.create(legacy);
        check(legacyId&&!changes.setPosition(legacyId,DynamicKind::Label,{1,2,3})&&!changes.setScope(legacyId,DynamicKind::Label,0,0,0),"legacy isolated");
        check(changes.setLabel(legacyId,123,"bytes",true)&&changes.get(legacyId,DynamicKind::Label,true)->text=="bytes","legacy text");
        // Boundary queries for every radius band and exact 3D filter.
        DynamicStore edges;
        for(float radius:{0.1f,128.0f,128.001f,512.0f,512.001f,2048.0f,2048.001f,5000.0f}){
            obj.world=-1;obj.player=-1;obj.streamDistance=radius;obj.position={-8192.0f,-256.0f,0};
            check(edges.create(obj)>0,"edge create");
            for(Position q:std::vector<Position>{{obj.position.x+radius,obj.position.y,0},{obj.position.x-radius,obj.position.y,0},
                {obj.position.x,obj.position.y+radius,0},{obj.position.x,obj.position.y-radius,0},
                {obj.position.x,obj.position.y,radius},{obj.position.x,obj.position.y,radius+1}})verify(edges,0,{},q);
        }
        // Reproducible randomized differential test, including cross-cell/range
        // mutations, dimension wildcards, cursor filtering, and erasure.
        DynamicStore random;std::mt19937 rng(20261228);
        auto pos=[&](){return Position{static_cast<float>(static_cast<int>(rng()%40001)-20000),static_cast<float>(static_cast<int>(rng()%40001)-20000),static_cast<float>(static_cast<int>(rng()%601)-300)};};
        auto world=[&](){return static_cast<int>(rng()%5)-1;};
        auto interior=[&](){return static_cast<int>(rng()%4)-1;};
        auto player=[&](){return static_cast<int>(rng()%4)-1;};
        auto radius=[&](){return static_cast<float>(1+rng()%5000);};
        for(unsigned n=0;n<2000;++n){
            DynamicItem i;i.kind=n%5==0?DynamicKind::Checkpoint:DynamicKind::Object;i.model=1000;
            i.position=pos();i.streamDistance=radius();i.size=static_cast<float>(1+rng()%500);i.world=world();i.interior=interior();i.player=player();i.priority=static_cast<int>(rng()%9)-4;
            check(random.create(i)>0,"random create");
        }
        for(unsigned n=0;n<700;++n){
            const auto id=1+rng()%2000;
            if(auto it=random.items().find(id);it!=random.items().end()){
                const auto kind=it->second.kind;const auto q=it->second.position;
                verify(random,static_cast<unsigned>(rng()%3),{static_cast<unsigned>(rng()%4),static_cast<unsigned>(rng()%3)},q,static_cast<unsigned>(rng()%1000));
                if(n%7==0)check(random.erase(id,kind),"random erase");
                else {
                    check(random.setPosition(id,kind,pos()),"random move");
                    check(random.setStreamDistance(id,kind,radius()),"random range");
                    check(random.setScope(id,kind,world(),interior(),player()),"random scope");
                }
            }
            verify(random,static_cast<unsigned>(rng()%3),{static_cast<unsigned>(rng()%4),static_cast<unsigned>(rng()%3)},pos());
        }
        random.eraseForPlayer(1);
        for(unsigned n=0;n<50;++n)verify(random,1,{},pos());
        check(random.visibleIds(0,{}, {std::numeric_limits<float>::infinity(),0,0}).empty(),"invalid index query");
        // Direct player-ID table must survive unordered_map rehashes and
        // invalidate slots at the same points as the existing callbacks.
        World w(256);const auto now=Clock::now();unsigned connects=0,disconnects=0,saves=0;
        w.setListener([&](const PlayerEvent& e){
            if(e.type==EventType::Connect){check(w.getById(e.playerId)!=nullptr,"connect slot missing");++connects;}
            if(e.type==EventType::Save){check(w.getById(e.playerId)!=nullptr,"save slot missing");++saves;}
            if(e.type==EventType::Disconnect){check(w.getById(e.playerId)==nullptr,"disconnect slot dangling");++disconnects;}
        });
        std::vector<const Player*> slots;
        for(unsigned n=0;n<256;++n){
            auto* p=w.join({123,static_cast<std::uint16_t>(n+1)},"Player"+std::to_string(n),"token",now);
            check(p&&p->id==n,"player join");slots.push_back(p);
        }
        for(unsigned n=0;n<256;++n)check(w.getById(n)==slots[n]&&std::as_const(w).getById(n)==slots[n],"player ID table rehash");
        check(!w.getById(256)&&!w.join({123,500},"Full","token",now),"player table capacity");
        const auto oldGeneration=slots[17]->generation;
        check(w.leave({123,18})&&!w.getById(17),"player slot clear");
        auto* again=w.join({123,500},"New","token",now);
        check(again&&again->id==17&&again->generation!=oldGeneration&&w.getById(17)==again,"player slot reuse");
        w.disconnectAll();
        check(w.count()==0&&connects==257&&disconnects==257&&saves==257,"player callbacks or cleanup");
        for(unsigned n=0;n<256;++n)check(!w.getById(n),"player table stale slot");
        std::cout<<"PASS spatial index: randomized differential, boundaries, scopes, movement, checkpoint priority, erasure and pagination\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
