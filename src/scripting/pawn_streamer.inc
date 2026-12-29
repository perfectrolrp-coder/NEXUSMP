    static float dynFloat(const cell* p,unsigned index){return std::bit_cast<float>(p[index]);}
    static void dynFilters(DynamicItem& item,const cell* p,unsigned n,unsigned start){
        if(n>=start)item.world=p[start];
        if(n>=start+1)item.interior=p[start+1];
        if(n>=start+2)item.player=p[start+2];
        if(n>=start+3)item.streamDistance=dynFloat(p,start+3);
    }
    static cell AMX_NATIVE_CALL dynObject(AMX* vm,const cell* p){
        unsigned n=nargs(p);if(n<7||n>14||p[1]<=0||(n>=13&&p[13]!=-1))return 0;
        DynamicItem i;i.model=p[1];i.position=readVector(p,2);i.rotation=readVector(p,5);
        dynFilters(i,p,n,8);if(n>=12)i.drawDistance=dynFloat(p,12);if(n>=14)i.priority=p[14];
        return self(vm)->world_.dynamic().create(std::move(i));
    }
    static cell AMX_NATIVE_CALL dynPickup(AMX* vm,const cell* p){
        unsigned n=nargs(p);if(n<5||n>11||p[1]<=0||p[2]<0||(n>=10&&p[10]!=-1))return 0;
        DynamicItem i;i.kind=DynamicKind::Pickup;i.model=p[1];i.type=p[2];i.position=readVector(p,3);i.streamDistance=200;
        dynFilters(i,p,n,6);if(n>=11)i.priority=p[11];
        return self(vm)->world_.dynamic().create(std::move(i));
    }
    static cell AMX_NATIVE_CALL dynLabel(AMX* vm,const cell* p){
        unsigned n=nargs(p);if(n<6||n>15||(n>=7&&p[7]!=65535)||(n>=8&&p[8]!=65535)||(n>=9&&p[9]!=0)||(n>=14&&p[14]!=-1))return 0;
        auto text=stringAt(vm,p[1],144);if(!text)return 0;
        DynamicItem i;i.kind=DynamicKind::Label;i.text=*text;i.color=static_cast<unsigned>(p[2]);i.position=readVector(p,3);i.drawDistance=dynFloat(p,6);i.streamDistance=200;
        dynFilters(i,p,n,10);if(n>=15)i.priority=p[15];
        return self(vm)->world_.dynamic().create(std::move(i));
    }
    static cell AMX_NATIVE_CALL dynCP(AMX* vm,const cell* p){
        unsigned n=nargs(p);if(n<4||n>10||(n>=9&&p[9]!=-1))return 0;
        DynamicItem i;i.kind=DynamicKind::Checkpoint;i.position=readVector(p,1);i.size=dynFloat(p,4);i.streamDistance=200;
        dynFilters(i,p,n,5);if(n>=10)i.priority=p[10];
        return self(vm)->world_.dynamic().create(std::move(i));
    }
    template<DynamicKind K> static cell AMX_NATIVE_CALL dynValid(AMX* vm,const cell* p){
        return argc(p,1)&&p[1]>0&&self(vm)->world_.dynamic().get(p[1],K)!=nullptr;
    }
    template<DynamicKind K> static cell AMX_NATIVE_CALL dynDestroy(AMX* vm,const cell* p){
        return argc(p,1)&&p[1]>0&&self(vm)->world_.dynamic().erase(p[1],K);
    }
    template<bool Rotation> static cell AMX_NATIVE_CALL dynGetVector(AMX* vm,const cell* p){
        if(!argc(p,4)||p[1]<=0)return 0;
        auto* i=self(vm)->world_.dynamic().get(p[1],DynamicKind::Object);if(!i)return 0;
        auto* x=span(vm,p[2],1);auto* y=span(vm,p[3],1);auto* z=span(vm,p[4],1);
        if(!x||!y||!z)return 0;
        auto a=Rotation?i->rotation:i->position;
        *x=std::bit_cast<cell>(a.x);*y=std::bit_cast<cell>(a.y);*z=std::bit_cast<cell>(a.z);return 1;
    }
    template<bool Rotation> static cell AMX_NATIVE_CALL dynSetVector(AMX* vm,const cell* p){
        if(!argc(p,4)||p[1]<=0)return 0;
        auto& store=self(vm)->world_.dynamic();auto a=readVector(p,2);
        if constexpr(Rotation)return store.setRotation(p[1],a);
        else return store.setPosition(p[1],DynamicKind::Object,a);
    }
    static cell AMX_NATIVE_CALL dynUpdateLabel(AMX* vm,const cell* p){
        if(!argc(p,3)||p[1]<=0)return 0;
        auto t=stringAt(vm,p[3],144);
        return t&&self(vm)->world_.dynamic().setLabel(p[1],static_cast<unsigned>(p[2]),std::move(*t));
    }
    static cell AMX_NATIVE_CALL dynVisible(AMX* vm,const cell* p){
        if(!argc(p,3)||p[3]<=0)return 0;
        auto* pl=player(vm,p);if(!pl)return 0;
        auto k=streamerKind(p[2]);if(!k)return 0;
        auto& store=self(vm)->world_.dynamic();auto* i=store.get(p[3],*k);return i&&store.visible(*i,pl->id,pl->dimension,pl->position);
    }
    static cell AMX_NATIVE_CALL dynInsideCP(AMX* vm,const cell* p){
        if(!argc(p,2)||p[2]<=0)return 0;
        auto* pl=player(vm,p);return pl&&pl->game.alive&&self(vm)->world_.dynamic().checkpoint(pl->id,pl->dimension,pl->position)==static_cast<unsigned>(p[2]);
    }

    static cell AMX_NATIVE_CALL dynSetPositionAny(AMX* vm,const cell* p){
        if(!argc(p,5)||p[2]<=0)return 0;
        auto k=streamerKind(p[1]);return k&&self(vm)->world_.dynamic().setPosition(p[2],*k,readVector(p,3));
    }
    static cell AMX_NATIVE_CALL dynGetPositionAny(AMX* vm,const cell* p){
        if(!argc(p,5)||p[2]<=0)return 0;
        auto k=streamerKind(p[1]);if(!k)return 0;
        auto* i=self(vm)->world_.dynamic().get(p[2],*k);
        auto* x=span(vm,p[3],1);auto* y=span(vm,p[4],1);auto* z=span(vm,p[5],1);
        if(!i||!x||!y||!z)return 0;
        *x=std::bit_cast<cell>(i->position.x);*y=std::bit_cast<cell>(i->position.y);*z=std::bit_cast<cell>(i->position.z);return 1;
    }
    static cell AMX_NATIVE_CALL dynSetScope(AMX* vm,const cell* p){
        if(!argc(p,5)||p[2]<=0)return 0;
        auto k=streamerKind(p[1]);return k&&self(vm)->world_.dynamic().setScope(p[2],*k,p[3],p[4],p[5]);
    }
    static cell AMX_NATIVE_CALL dynGetScope(AMX* vm,const cell* p){
        if(!argc(p,5)||p[2]<=0)return 0;
        auto k=streamerKind(p[1]);if(!k)return 0;
        auto* i=self(vm)->world_.dynamic().get(p[2],*k);
        auto* w=span(vm,p[3],1);auto* in=span(vm,p[4],1);auto* pl=span(vm,p[5],1);
        if(!i||!w||!in||!pl)return 0;
        *w=i->world;*in=i->interior;*pl=i->player;return 1;
    }
    static cell AMX_NATIVE_CALL dynSetDistance(AMX* vm,const cell* p){
        if(!argc(p,3)||p[2]<=0)return 0;
        auto k=streamerKind(p[1]);return k&&self(vm)->world_.dynamic().setStreamDistance(p[2],*k,dynFloat(p,3));
    }
    static cell AMX_NATIVE_CALL dynGetDistance(AMX* vm,const cell* p){
        if(!argc(p,2)||p[2]<=0)return std::bit_cast<cell>(-1.0f);
        auto k=streamerKind(p[1]);auto* i=k?self(vm)->world_.dynamic().get(p[2],*k):nullptr;
        return std::bit_cast<cell>(i?i->streamDistance:-1.0f);
    }
    static cell AMX_NATIVE_CALL dynCountVisible(AMX* vm,const cell* p){
        if(!argc(p,2))return -1;
        auto* pl=player(vm,p);auto k=streamerKind(p[2]);if(!pl||(p[2]!=-1&&!k))return -1;
        auto& store=self(vm)->world_.dynamic();cell count=0;
        for(auto id:store.visibleIds(pl->id,pl->dimension,pl->position)){
            const auto& item=store.items().at(id);if(!item.legacy&&(!k||item.kind==*k))++count;
        }
        return count;
    }
