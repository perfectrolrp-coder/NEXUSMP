    static int lcPlayerState(lua_State* s){auto* p=player(s);return integer(s,!p?0:!p->game.alive?7:p->vehicleId?(p->vehicleSeat==0?2:3):1);}
    static int lcAnyVehicle(lua_State* s){auto* p=player(s);return boolean(s,p&&p->vehicleId);}
    static int lcInVehicle(lua_State* s){auto* p=player(s);unsigned id=0;return boolean(s,p&&p->vehicleId&&unsignedArg(s,2,id)&&p->vehicleId==id);}
    static int lcRange(lua_State* s){auto* p=player(s);float r=0;Position pos;return boolean(s,p&&floatArg(s,2,r)&&r>=0&&r<=100000&&readVector(s,3,pos,20000)&&distanceSquared(p->position,pos)<=r*r);}
    static int lcDistance(lua_State* s){auto* p=player(s);Position pos;if(!p||!readVector(s,2,pos,20000)){active_->api_.pushnil(s);return 1;}active_->api_.pushnumber(s,std::sqrt(distanceSquared(p->position,pos)));return 1;}
    static int lcPing(lua_State* s){auto* p=player(s);return integer(s,p?p->joinLatencyMs:0);}
    static int lcVehicleModel(lua_State* s){auto* v=vehicle(s);return integer(s,v?v->model:0);}
    static int lcNpc(lua_State* s){return boolean(s,false);}
    static int lcMessage(lua_State* s){auto* p=player(s);unsigned color=0;auto text=textArg(s,3,200);return boolean(s,p&&unsignedArg(s,2,color)&&text&&active_->world_.message(p->id,*text,color));}
    static int lcMessageAll(lua_State* s){
        unsigned color=0;auto text=textArg(s,2,200);
        if(!unsignedArg(s,1,color)||!text||!validText(*text,200))return boolean(s,false);
        for(const auto& [peer,p]:active_->world_.players())active_->world_.message(p.id,*text,color);
        return boolean(s,true);
    }
    static int lcDialog(lua_State* s){
        auto* p=player(s);int d=0;if(!p||!signedArg(s,2,d))return boolean(s,false);
        if(d==-1)return boolean(s,active_->world_.showLegacyDialog(p->id,-1,0,"","","",""));
        unsigned style=0;auto title=textArg(s,4,64),body=textArg(s,5,4096),b1=textArg(s,6,32),b2=textArg(s,7,32);
        return boolean(s,unsignedArg(s,3,style)&&title&&body&&b1&&b2&&active_->world_.showLegacyDialog(p->id,d,style,*title,*body,*b1,*b2));
    }
    static int lcDialogId(lua_State* s){auto* p=player(s);return integer(s,p&&p->game.legacyDialog?static_cast<int>(p->game.legacyDialog->id):-1);}
    static PlayerTextDraw* luaTextdraw(lua_State* s){auto* p=player(s);unsigned id=0;if(!p||!unsignedArg(s,2,id))return nullptr;auto it=p->game.textdraws.find(id);return it==p->game.textdraws.end()?nullptr:&it->second;}
    static int lcCreatePTD(lua_State* s){auto* p=player(s);float x=0,y=0;auto text=textArg(s,4,255);return integer(s,p&&floatArg(s,2,x)&&floatArg(s,3,y)&&text?active_->world_.createTextdraw(p->id,x,y,*text):65535);}
    static int lcDestroyPTD(lua_State* s){auto* p=player(s);unsigned id=0;return boolean(s,p&&unsignedArg(s,2,id)&&p->game.textdraws.erase(id));}
    template<bool show>static int lcShowPTD(lua_State* s){auto* t=luaTextdraw(s);if(!t)return boolean(s,false);t->shown=show;return boolean(s,true);}
    static int lcSetPTDString(lua_State* s){auto* t=luaTextdraw(s);auto value=textArg(s,3,255);if(!t||!value||!validText(*value,255,true))return boolean(s,false);t->text=*value;return boolean(s,true);}
    template<unsigned PlayerTextDraw::*Field,unsigned Max>static int lcPTDUint(lua_State* s){auto* t=luaTextdraw(s);unsigned v=0;if(!t||!unsignedArg(s,3,v)||v>Max)return boolean(s,false);t->*Field=v;return boolean(s,true);}
    template<bool PlayerTextDraw::*Field>static int lcPTDBool(lua_State* s){auto* t=luaTextdraw(s);if(!t||active_->api_.type(s,3)!=LuaBoolean)return boolean(s,false);t->*Field=active_->api_.toboolean(s,3)!=0;return boolean(s,true);}
    template<float PlayerTextDraw::*X,float PlayerTextDraw::*Y>static int lcPTDPair(lua_State* s){auto* t=luaTextdraw(s);float x=0,y=0;if(!t||!floatArg(s,3,x)||!floatArg(s,4,y)||std::abs(x)>4096||std::abs(y)>4096)return boolean(s,false);t->*X=x;t->*Y=y;return boolean(s,true);}
    static int lcVehicleAngle(lua_State* s){auto* v=vehicle(s);if(!v){active_->api_.pushnil(s);return 1;}active_->api_.pushnumber(s,v->angle);return 1;}
    static int lcSetVehicleAngle(lua_State* s){auto* v=vehicle(s);float angle=0;if(!v||!floatArg(s,2,angle)||angle<0||angle>=360)return boolean(s,false);v->angle=angle;return boolean(s,true);}
    static int lcRespawnVehicle(lua_State* s){unsigned id=0;return boolean(s,unsignedArg(s,1,id)&&active_->world_.respawnVehicle(id));}
    static int lcVehicleHealth(lua_State* s){auto* v=vehicle(s);if(!v){active_->api_.pushnil(s);return 1;}active_->api_.pushnumber(s,v->health);return 1;}
    static int lcSetVehicleHealth(lua_State* s){auto* v=vehicle(s);float h=0;if(!v||!floatArg(s,2,h)||h<0||h>10000)return boolean(s,false);v->health=h;return boolean(s,true);}
    static int lcVehicleColor(lua_State* s){auto* v=vehicle(s);int a=0,b=0;if(!v||!signedArg(s,2,a)||!signedArg(s,3,b)||a<-1||a>255||b<-1||b>255)return boolean(s,false);v->color1=a;v->color2=b;return boolean(s,true);}
