    static cell AMX_NATIVE_CALL scenePickup(AMX* vm,const cell* p){
        unsigned n=nargs(p);if(n<5||n>6||p[1]<=0||p[2]<0)return -1;
        DynamicItem i;i.legacy=true;i.kind=DynamicKind::Pickup;i.model=p[1];i.type=p[2];i.position=readVector(p,3);i.streamDistance=200;i.world=n==6?p[6]:0;
        auto id=self(vm)->world_.dynamic().create(std::move(i));return id?static_cast<cell>(id):-1;
    }
    static cell AMX_NATIVE_CALL sceneLabel(AMX* vm,const cell* p){
        unsigned n=nargs(p);if(n<7||n>8||(n==8&&p[8]!=0))return 65535;
        auto t=stringAt(vm,p[1],144);if(!t||!validText(*t,144,true))return 65535;
        DynamicItem i;i.legacy=true;i.kind=DynamicKind::Label;i.text=*t;i.color=static_cast<unsigned>(p[2]);i.position=readVector(p,3);
        i.drawDistance=i.streamDistance=dynFloat(p,6);i.world=p[7];
        auto id=self(vm)->world_.dynamic().create(std::move(i));return id?static_cast<cell>(id):65535;
    }
    template<DynamicKind K> static cell AMX_NATIVE_CALL sceneDestroy(AMX* vm,const cell* p){
        return argc(p,1)&&p[1]>0&&self(vm)->world_.dynamic().erase(p[1],K,true);
    }
    static cell AMX_NATIVE_CALL sceneUpdateLabel(AMX* vm,const cell* p){
        if(!argc(p,3)||p[1]<=0)return 0;
        auto t=stringAt(vm,p[3],144);
        return t&&validText(*t,144,true)&&self(vm)->world_.dynamic().setLabel(p[1],static_cast<unsigned>(p[2]),std::move(*t),true);
    }
    static cell AMX_NATIVE_CALL sceneCheckpoint(AMX* vm,const cell* p){
        return argc(p,5)&&p[1]>=0&&self(vm)->world_.setCheckpoint(p[1],readVector(p,2),dynFloat(p,5));
    }
    template<bool Disable> static cell AMX_NATIVE_CALL sceneCPAction(AMX* vm,const cell* p){
        if(!argc(p,1)||p[1]<0)return 0;
        if constexpr(Disable)return self(vm)->world_.disableCheckpoint(p[1]);
        return self(vm)->world_.insideCheckpoint(p[1]);
    }
    static cell AMX_NATIVE_CALL sceneMapIcon(AMX* vm,const cell* p){
        unsigned n=nargs(p);return n>=7&&n<=8&&p[1]>=0&&p[2]>=0&&p[6]>=0&&
            self(vm)->world_.setMapIcon(p[1],p[2],MapIcon{readVector(p,3),static_cast<unsigned>(p[6]),static_cast<unsigned>(p[7]),n==8?static_cast<unsigned>(p[8]):0});
    }
    static cell AMX_NATIVE_CALL sceneRemoveMapIcon(AMX* vm,const cell* p){
        return argc(p,2)&&p[1]>=0&&p[2]>=0&&self(vm)->world_.removeMapIcon(p[1],p[2]);
    }
    template<bool All> static cell AMX_NATIVE_CALL sceneGameText(AMX* vm,const cell* p){
        constexpr unsigned offset=All?0:1;
        if(!argc(p,3+offset)||(!All&&p[1]<0)||p[2+offset]<=0||p[3+offset]<0)return 0;
        auto t=stringAt(vm,p[1+offset],144);if(!t)return 0;
        if constexpr(All)return self(vm)->world_.gameTextAll(*t,p[2],p[3]);
        return self(vm)->world_.gameText(p[1],*t,p[3],p[4]);
    }
