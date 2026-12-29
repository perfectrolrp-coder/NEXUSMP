    static int luaScenePickup(lua_State* s){
        DynamicItem i;i.legacy=true;i.kind=DynamicKind::Pickup;i.streamDistance=200;i.world=0;
        int n=active_->api_.gettop(s);if(n<5||n>6||!unsignedArg(s,1,i.model)||!unsignedArg(s,2,i.type)||!readVector(s,3,i.position,20000)||(n==6&&!signedArg(s,6,i.world)))return integer(s,-1);
        auto id=active_->world_.dynamic().create(std::move(i));return integer(s,id?static_cast<int>(id):-1);
    }
    static int luaSceneLabel(lua_State* s){
        DynamicItem i;i.legacy=true;i.kind=DynamicKind::Label;
        int n=active_->api_.gettop(s);auto t=textArg(s,1,144);
        if(n<7||n>8||!t||!validText(*t,144,true)||!unsignedArg(s,2,i.color)||!readVector(s,3,i.position,20000)||!floatArg(s,6,i.drawDistance)||!signedArg(s,7,i.world)||!luaDynFixed(s,n,8,0))return integer(s,65535);
        i.text=*t;i.streamDistance=i.drawDistance;auto id=active_->world_.dynamic().create(std::move(i));return integer(s,id?id:65535);
    }
    template<DynamicKind K> static int luaSceneDestroy(lua_State* s){
        unsigned id=0;return boolean(s,unsignedArg(s,1,id)&&active_->world_.dynamic().erase(id,K,true));
    }
    static int luaSceneUpdateLabel(lua_State* s){
        unsigned id=0,color=0;auto t=textArg(s,3,144);
        return boolean(s,t&&validText(*t,144,true)&&unsignedArg(s,1,id)&&unsignedArg(s,2,color)&&active_->world_.dynamic().setLabel(id,color,std::move(*t),true));
    }
    static int luaSceneCheckpoint(lua_State* s){
        unsigned id=0;Position pos{};float radius=0;
        return boolean(s,unsignedArg(s,1,id)&&readVector(s,2,pos,20000)&&floatArg(s,5,radius)&&active_->world_.setCheckpoint(id,pos,radius));
    }
    template<bool Disable> static int luaSceneCPAction(lua_State* s){
        unsigned id=0;if(!unsignedArg(s,1,id))return boolean(s,false);
        if constexpr(Disable)return boolean(s,active_->world_.disableCheckpoint(id));
        return boolean(s,active_->world_.insideCheckpoint(id));
    }
    static int luaSceneMapIcon(lua_State* s){
        unsigned id=0,slot=0;MapIcon i;int n=active_->api_.gettop(s);
        return boolean(s,n>=7&&n<=8&&unsignedArg(s,1,id)&&unsignedArg(s,2,slot)&&readVector(s,3,i.position,20000)&&unsignedArg(s,6,i.type)&&unsignedArg(s,7,i.color)&&(n==7||unsignedArg(s,8,i.style))&&active_->world_.setMapIcon(id,slot,i));
    }
    static int luaSceneRemoveMapIcon(lua_State* s){
        unsigned id=0,slot=0;return boolean(s,unsignedArg(s,1,id)&&unsignedArg(s,2,slot)&&active_->world_.removeMapIcon(id,slot));
    }
    template<bool All> static int luaSceneGameText(lua_State* s){
        constexpr int offset=All?0:1;unsigned id=0,duration=0,style=0;
        auto t=textArg(s,1+offset,144);
        if(!t||(!All&&!unsignedArg(s,1,id))||!unsignedArg(s,2+offset,duration)||!unsignedArg(s,3+offset,style))return boolean(s,false);
        if constexpr(All)return boolean(s,active_->world_.gameTextAll(*t,duration,style));
        return boolean(s,active_->world_.gameText(id,*t,duration,style));
    }
