#include "engine/scene.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace engine;
void check(bool ok,const char* error){if(!ok)throw std::runtime_error(error);}
std::uint64_t serial(const std::string& response){
    std::istringstream in(response);std::string protocol,command;std::uint64_t id=0;
    check(bool(in>>protocol>>command>>id)&&protocol=="ME1"&&command=="SCENE"&&id,"invalid snapshot header");
    return id;
}
int main(){
    try{
        auto now=Clock::now();World w(64);SceneCache cache(w);
        auto* p=w.join({1,1},"One","secret1",now);auto* q=w.join({2,2},"Two","secret2",now);
        check(p&&q&&p->generation!=q->generation,"unique generations");
        for(unsigned i=0;i<50;++i)check(w.entities().createObject(100,{},{}),"object init");
        auto first=cache.page(*p,0,0,now);auto id=serial(first);
        check(first.size()<=1200&&first.find("secret")==std::string::npos,"datagram bounds and privacy");
        auto second=cache.page(*p,id,1,now);
        check(serial(second)==id&&second.size()<=1200,"second page");
        check(w.entities().eraseObject(17)&&cache.page(*p,id,1,now)==second,"immutable page");
        check(cache.page(*q,id,1,now)=="ME1 ERR SCENE_STALE","not transferable");
        check(cache.page(*p,id,9999,now)=="ME1 ERR BAD_CURSOR","bad cursor");
        check(cache.page(*p,0,0,now)=="ME1 ERR SCENE_RATE","cooldown");
        check(w.setPlayerWorld(p->id,1)&&w.setPlayerWorld(p->id,0),"dimension transition");
        check(cache.page(*p,id,1,now)=="ME1 ERR SCENE_STALE","dimension roundtrip invalidates");
        auto next=serial(cache.page(*p,0,0,now+SceneCache::cooldown));
        check(next!=id,"serial increment");
        check(cache.page(*p,next,1,now+SceneCache::cooldown+SceneCache::lifetime)=="ME1 ERR SCENE_STALE","expiry");
        auto generation=p->generation;auto oldId=p->id;
        check(w.leave({1,1}),"leave");p=w.join({1,1},"One","secret3",now+SceneCache::cooldown);
        check(p&&p->id==oldId&&p->generation!=generation,"reused ID new identity");
        check(cache.page(*p,next,0,now+SceneCache::cooldown)=="ME1 ERR SCENE_STALE","old session stale");
        cache.tick(now+SceneCache::cooldown);
        auto fresh=serial(cache.page(*p,0,0,now+SceneCache::cooldown));
        check(cache.end(*p,fresh,now+SceneCache::cooldown)=="ME1 OK"&&cache.page(*p,fresh,0,now+SceneCache::cooldown)=="ME1 ERR SCENE_STALE","release");
        // Fill 32 independent captures, then verify refusal and recovery.
        std::vector<Player*> viewers;
        for(unsigned i=0;i<SceneCache::maxSnapshots+1;++i){
            auto* v=w.join({3,static_cast<std::uint16_t>(10+i)},"User"+std::to_string(i),"token",now);
            check(v!=nullptr,"join viewer");viewers.push_back(v);
        }
        const auto later=now+std::chrono::seconds(2);
        for(unsigned i=0;i<SceneCache::maxSnapshots;++i)serial(cache.page(*viewers[i],0,0,later));
        check(cache.page(*viewers.back(),0,0,later)=="ME1 ERR SCENE_BUSY","global cap");
        cache.tick(later+SceneCache::lifetime);
        serial(cache.page(*viewers.back(),0,0,later+SceneCache::lifetime));
        // Ensure oversized scenes fail atomically rather than silently truncating.
        DynamicItem item;item.kind=DynamicKind::Label;item.text=std::string(144,'x');
        for(unsigned i=0;i<4000;++i)check(w.dynamic().create(item)!=0,"large scene init");
        check(cache.page(*p,0,0,later+SceneCache::lifetime)=="ME1 ERR SCENE_TOO_LARGE","oversized scene");
        check(cache.page(*p,0,0,later+SceneCache::lifetime)=="ME1 ERR SCENE_RATE","oversized cooldown");
        std::cout<<"PASS: immutable scene, authorization, rate, expiry, session identity and bounded captures\n";
        return 0;
    }catch(const std::exception& ex){std::cerr<<ex.what()<<'\n';return 1;}
}
