    static cell AMX_NATIVE_CALL mobSeat(AMX* vm,const cell* p){
        if(!argc(p,1))return -1;
        auto* pl=player(vm,p);return pl?pl->vehicleSeat:-1;
    }
    static cell AMX_NATIVE_CALL mobSeats(AMX* vm,const cell* p){
        return argc(p,2)&&p[1]>0&&p[2]>0&&self(vm)->world_.setVehicleSeats(p[1],p[2]);
    }
    static cell AMX_NATIVE_CALL mobSetVelocity(AMX* vm,const cell* p){
        return argc(p,4)&&p[1]>0&&self(vm)->world_.setVehicleVelocity(p[1],readVector(p,2));
    }
    static cell AMX_NATIVE_CALL mobGetVelocity(AMX* vm,const cell* p){
        if(!argc(p,4))return 0;
        auto* v=vehicle(vm,p);auto* x=span(vm,p[2],1);auto* y=span(vm,p[3],1);auto* z=span(vm,p[4],1);
        if(!v||!x||!y||!z)return 0;
        *x=std::bit_cast<cell>(v->velocity.x);*y=std::bit_cast<cell>(v->velocity.y);*z=std::bit_cast<cell>(v->velocity.z);return 1;
    }
    static cell AMX_NATIVE_CALL mobSetParams(AMX* vm,const cell* p){
        if(!argc(p,8)||p[1]<=0)return 0;
        std::array<int,7> params{};for(unsigned i=0;i<7;++i)params[i]=p[i+2];
        return self(vm)->world_.setVehicleParams(p[1],params);
    }
    static cell AMX_NATIVE_CALL mobGetParams(AMX* vm,const cell* p){
        if(!argc(p,8))return 0;
        auto* v=vehicle(vm,p);if(!v)return 0;
        std::array<cell*,7> out{};
        for(unsigned i=0;i<7;++i){out[i]=span(vm,p[i+2],1);if(!out[i])return 0;}
        for(unsigned i=0;i<7;++i)*out[i]=v->params[i];
        return 1;
    }
    static cell AMX_NATIVE_CALL mobSetPlate(AMX* vm,const cell* p){
        if(!argc(p,2)||p[1]<=0)return 0;
        auto t=stringAt(vm,p[2],32);return t&&self(vm)->world_.setVehiclePlate(p[1],*t);
    }
    static cell AMX_NATIVE_CALL mobGetPlate(AMX* vm,const cell* p){
        if(!argc(p,3)||p[3]<=0)return 0;
        auto* v=vehicle(vm,p);if(!v||static_cast<std::size_t>(p[3])<=v->plate.size())return 0;
        return writeText(vm,p[2],p[3],v->plate)>=0;
    }
    static cell AMX_NATIVE_CALL mobWeaponSlot(AMX*,const cell* p){
        return argc(p,1)&&p[1]>=0?weaponSlot(p[1]):-1;
    }
    static cell AMX_NATIVE_CALL mobWeaponData(AMX* vm,const cell* p){
        if(!argc(p,4)||p[1]<0||p[2]<0)return 0;
        auto* w=span(vm,p[3],1);auto* a=span(vm,p[4],1);unsigned weapon=0,ammo=0;
        if(!w||!a||!self(vm)->world_.getWeaponData(p[1],p[2],weapon,ammo))return 0;
        *w=weapon;*a=ammo;return 1;
    }
    static cell AMX_NATIVE_CALL mobSetAction(AMX* vm,const cell* p){
        return argc(p,2)&&p[1]>=0&&p[2]>=0&&self(vm)->world_.setSpecialAction(p[1],p[2]);
    }
    static cell AMX_NATIVE_CALL mobGetAction(AMX* vm,const cell* p){
        if(!argc(p,1))return 0;
        auto* pl=player(vm,p);return pl?static_cast<cell>(pl->game.specialAction):0;
    }
