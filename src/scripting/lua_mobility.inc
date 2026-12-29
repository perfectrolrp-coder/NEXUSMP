    static int luaMobSeat(lua_State* s){auto* p=player(s);return integer(s,p?p->vehicleSeat:-1);}
    static int luaMobSeats(lua_State* s){unsigned id=0,count=0;return boolean(s,unsignedArg(s,1,id)&&unsignedArg(s,2,count)&&active_->world_.setVehicleSeats(id,count));}
    static int luaMobSetVelocity(lua_State* s){unsigned id=0;Position pos{};return boolean(s,unsignedArg(s,1,id)&&readVector(s,2,pos,500)&&active_->world_.setVehicleVelocity(id,pos));}
    static int luaMobGetVelocity(lua_State* s){auto* v=vehicle(s);return vector(s,v?&v->velocity:nullptr);}
    static int luaMobSetParams(lua_State* s){
        unsigned id=0;std::array<int,7> params{};if(!unsignedArg(s,1,id)||active_->api_.gettop(s)!=8)return boolean(s,false);
        for(unsigned i=0;i<7;++i)if(!signedArg(s,i+2,params[i]))return boolean(s,false);
        return boolean(s,active_->world_.setVehicleParams(id,params));
    }
    static int luaMobGetParams(lua_State* s){
        auto* v=vehicle(s);if(!v){active_->api_.pushnil(s);return 1;}
        for(auto val:v->params)active_->api_.pushinteger(s,val);
        return 7;
    }
    static int luaMobSetPlate(lua_State* s){unsigned id=0;auto t=textArg(s,2,32);return boolean(s,unsignedArg(s,1,id)&&t&&active_->world_.setVehiclePlate(id,*t));}
    static int luaMobGetPlate(lua_State* s){auto* v=vehicle(s);if(!v)active_->api_.pushnil(s);else active_->api_.pushlstring(s,v->plate.data(),v->plate.size());return 1;}
    static int luaMobWeaponSlot(lua_State* s){unsigned w=0;return integer(s,unsignedArg(s,1,w)?weaponSlot(w):-1);}
    static int luaMobWeaponData(lua_State* s){
        unsigned id=0,slot=0,w=0,a=0;
        if(!unsignedArg(s,1,id)||!unsignedArg(s,2,slot)||!active_->world_.getWeaponData(id,slot,w,a)){active_->api_.pushnil(s);return 1;}
        active_->api_.pushinteger(s,w);active_->api_.pushinteger(s,a);return 2;
    }
    static int luaMobSetAction(lua_State* s){unsigned id=0,action=0;return boolean(s,unsignedArg(s,1,id)&&unsignedArg(s,2,action)&&active_->world_.setSpecialAction(id,action));}
    static int luaMobGetAction(lua_State* s){auto* p=player(s);return integer(s,p?p->game.specialAction:0);}
