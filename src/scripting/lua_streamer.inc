    static bool luaDynFilters(lua_State* s,DynamicItem& i,int n,int start){
        return (n<start||signedArg(s,start,i.world))&&(n<start+1||signedArg(s,start+1,i.interior))&&
               (n<start+2||signedArg(s,start+2,i.player))&&(n<start+3||floatArg(s,start+3,i.streamDistance));
    }
    static bool luaDynArea(lua_State* s,int n,int index){int a=-1;return n<index||(signedArg(s,index,a)&&a==-1);}
    static bool luaDynFixed(lua_State* s,int n,int index,int expected){int a=expected;return n<index||(signedArg(s,index,a)&&a==expected);}
    static int luaDynObject(lua_State* s){
        DynamicItem i;int n=active_->api_.gettop(s);
        if(n<7||n>14||!unsignedArg(s,1,i.model)||!readVector(s,2,i.position,20000)||!readVector(s,5,i.rotation,360)||
           !luaDynFilters(s,i,n,8)||(n>=12&&!floatArg(s,12,i.drawDistance))||!luaDynArea(s,n,13)||
           (n>=14&&!signedArg(s,14,i.priority)))return integer(s,0);
        return integer(s,active_->world_.dynamic().create(std::move(i)));
    }
    static int luaDynPickup(lua_State* s){
        DynamicItem i;i.kind=DynamicKind::Pickup;i.streamDistance=200;int n=active_->api_.gettop(s);
        if(n<5||n>11||!unsignedArg(s,1,i.model)||!unsignedArg(s,2,i.type)||!readVector(s,3,i.position,20000)||
           !luaDynFilters(s,i,n,6)||!luaDynArea(s,n,10)||(n>=11&&!signedArg(s,11,i.priority)))return integer(s,0);
        return integer(s,active_->world_.dynamic().create(std::move(i)));
    }
    static int luaDynLabel(lua_State* s){
        DynamicItem i;i.kind=DynamicKind::Label;i.streamDistance=200;int n=active_->api_.gettop(s);
        auto t=textArg(s,1,144);if(n<6||n>15||!t||!unsignedArg(s,2,i.color)||!readVector(s,3,i.position,20000)||
           !floatArg(s,6,i.drawDistance)||!luaDynFixed(s,n,7,65535)||!luaDynFixed(s,n,8,65535)||!luaDynFixed(s,n,9,0)||
           !luaDynFilters(s,i,n,10)||!luaDynArea(s,n,14)||(n>=15&&!signedArg(s,15,i.priority)))return integer(s,0);
        i.text=*t;return integer(s,active_->world_.dynamic().create(std::move(i)));
    }
    static int luaDynCP(lua_State* s){
        DynamicItem i;i.kind=DynamicKind::Checkpoint;i.streamDistance=200;int n=active_->api_.gettop(s);
        if(n<4||n>10||!readVector(s,1,i.position,20000)||!floatArg(s,4,i.size)||!luaDynFilters(s,i,n,5)||
           !luaDynArea(s,n,9)||(n>=10&&!signedArg(s,10,i.priority)))return integer(s,0);
        return integer(s,active_->world_.dynamic().create(std::move(i)));
    }
    template<DynamicKind K> static const DynamicItem* luaDynGet(lua_State* s){unsigned id=0;return unsignedArg(s,1,id)?active_->world_.dynamic().get(id,K):nullptr;}
    template<DynamicKind K> static int luaDynValid(lua_State* s){return boolean(s,luaDynGet<K>(s)!=nullptr);}
    template<DynamicKind K> static int luaDynDestroy(lua_State* s){unsigned id=0;return boolean(s,unsignedArg(s,1,id)&&active_->world_.dynamic().erase(id,K));}
    template<bool Rotation> static int luaDynGetVector(lua_State* s){auto* i=luaDynGet<DynamicKind::Object>(s);return vector(s,i?(Rotation?&i->rotation:&i->position):nullptr);}
    template<bool Rotation> static int luaDynSetVector(lua_State* s){
        unsigned id=0;Position q;
        if(!unsignedArg(s,1,id)||!readVector(s,2,q,Rotation?360:20000))return boolean(s,false);
        auto& store=active_->world_.dynamic();
        if constexpr(Rotation)return boolean(s,store.setRotation(id,q));
        else return boolean(s,store.setPosition(id,DynamicKind::Object,q));
    }
    static int luaDynUpdateLabel(lua_State* s){
        unsigned id=0,color=0;auto t=textArg(s,3,144);
        return boolean(s,t&&unsignedArg(s,1,id)&&unsignedArg(s,2,color)&&active_->world_.dynamic().setLabel(id,color,std::move(*t)));
    }
    static int luaDynVisible(lua_State* s){
        auto* p=player(s);unsigned type=0,id=0;if(!p||!unsignedArg(s,2,type)||!unsignedArg(s,3,id))return boolean(s,false);
        if(type>5)return boolean(s,false);
        auto k=streamerKind(static_cast<int>(type));if(!k)return boolean(s,false);
        auto& store=active_->world_.dynamic();auto* i=store.get(id,*k);return boolean(s,i&&store.visible(*i,p->id,p->dimension,p->position));
    }
    static int luaDynInsideCP(lua_State* s){
        auto* p=player(s);unsigned id=0;return boolean(s,p&&p->game.alive&&unsignedArg(s,2,id)&&id&&active_->world_.dynamic().checkpoint(p->id,p->dimension,p->position)==id);
    }

    static std::optional<DynamicKind> luaDynKind(lua_State* s,int index){
        int type=0;return signedArg(s,index,type)?streamerKind(type):std::nullopt;
    }
    static int luaDynSetPositionAny(lua_State* s){
        unsigned id=0;Position p;auto k=luaDynKind(s,1);
        return boolean(s,active_->api_.gettop(s)==5&&k&&unsignedArg(s,2,id)&&readVector(s,3,p,20000)&&active_->world_.dynamic().setPosition(id,*k,p));
    }
    static int luaDynGetPositionAny(lua_State* s){
        unsigned id=0;auto k=luaDynKind(s,1);auto* i=active_->api_.gettop(s)==2&&k&&unsignedArg(s,2,id)?active_->world_.dynamic().get(id,*k):nullptr;
        return vector(s,i?&i->position:nullptr);
    }
    static int luaDynSetScope(lua_State* s){
        unsigned id=0;int w=0,in=0,pl=0;auto k=luaDynKind(s,1);
        return boolean(s,active_->api_.gettop(s)==5&&k&&unsignedArg(s,2,id)&&signedArg(s,3,w)&&signedArg(s,4,in)&&signedArg(s,5,pl)&&active_->world_.dynamic().setScope(id,*k,w,in,pl));
    }
    static int luaDynGetScope(lua_State* s){
        unsigned id=0;auto k=luaDynKind(s,1);auto* i=active_->api_.gettop(s)==2&&k&&unsignedArg(s,2,id)?active_->world_.dynamic().get(id,*k):nullptr;
        if(!i){active_->api_.pushnil(s);return 1;}
        active_->api_.pushinteger(s,i->world);active_->api_.pushinteger(s,i->interior);active_->api_.pushinteger(s,i->player);return 3;
    }
    static int luaDynSetDistance(lua_State* s){
        unsigned id=0;float distance=0;auto k=luaDynKind(s,1);
        return boolean(s,active_->api_.gettop(s)==3&&k&&unsignedArg(s,2,id)&&floatArg(s,3,distance)&&active_->world_.dynamic().setStreamDistance(id,*k,distance));
    }
    static int luaDynGetDistance(lua_State* s){
        unsigned id=0;auto k=luaDynKind(s,1);auto* i=active_->api_.gettop(s)==2&&k&&unsignedArg(s,2,id)?active_->world_.dynamic().get(id,*k):nullptr;
        active_->api_.pushnumber(s,i?i->streamDistance:-1.0);return 1;
    }
    static int luaDynCountVisible(lua_State* s){
        const auto n=active_->api_.gettop(s);int type=-1;auto* p=player(s);
        if(!p||n<1||n>2||(n==2&&!signedArg(s,2,type)))return integer(s,-1);
        auto k=streamerKind(type);if(type!=-1&&!k)return integer(s,-1);
        auto& store=active_->world_.dynamic();unsigned count=0;
        for(auto id:store.visibleIds(p->id,p->dimension,p->position)){
            const auto& i=store.items().at(id);if(!i.legacy&&(!k||i.kind==*k))++count;
        }
        return integer(s,count);
    }
