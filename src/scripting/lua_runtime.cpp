#include "engine/scripting/runtime.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <cmath>
#include <cstring>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

// Lua 5.4 public C ABI, default numeric configuration only.
// Dynamic linking avoids a mandatory Lua dependency in the core build.
// See https://www.lua.org/manual/5.4/manual.html#4
struct lua_State;
struct lua_Debug;
using LuaInteger=long long;
using LuaNumber=double;
using LuaContext=std::intptr_t;
using LuaCFunction=int(*)(lua_State*);
using LuaKFunction=int(*)(lua_State*,int,LuaContext);
using LuaHook=void(*)(lua_State*,lua_Debug*);
using LuaAlloc=void*(*)(void*,void*,std::size_t,std::size_t);

namespace engine {
namespace {
constexpr int LuaOk=0, LuaNil=0, LuaFunction=6, LuaString=4, LuaNumberType=3, LuaBoolean=1, LuaMaskCount=8;
class SharedLibrary {
public:
    explicit SharedLibrary(const std::string& explicitPath){
#ifdef _WIN32
        const char* defaults[]={"lua54.dll","lua5.4.dll"};
#else
        const char* defaults[]={"liblua5.4.so.0","liblua5.4.so","liblua.5.4.dylib"};
#endif
        if(!explicitPath.empty())open(explicitPath.c_str());
        else for(const auto* name:defaults){open(name);if(handle_)break;}
        if(!handle_)throw std::runtime_error("Lua 5.4 runtime library not found (set lua_library or install Lua 5.4)");
    }
    ~SharedLibrary(){
#ifdef _WIN32
        if(handle_)FreeLibrary(static_cast<HMODULE>(handle_));
#else
        if(handle_)dlclose(handle_);
#endif
    }
    SharedLibrary(const SharedLibrary&)=delete;
    SharedLibrary& operator=(const SharedLibrary&)=delete;
    template<class T> T symbol(const char* name)const{
#ifdef _WIN32
        auto p=GetProcAddress(static_cast<HMODULE>(handle_),name);
#else
        auto p=dlsym(handle_,name);
#endif
        if(!p)throw std::runtime_error(std::string("Lua 5.4 ABI missing symbol: ")+name);
        return reinterpret_cast<T>(p);
    }
private:
    void* handle_=nullptr;
    void open(const char* path){
#ifdef _WIN32
        handle_=LoadLibraryA(path);
#else
        handle_=dlopen(path,RTLD_NOW|RTLD_LOCAL);
#endif
    }
};
struct Api{
    lua_State*(*newstate)(LuaAlloc,void*);
    void(*close)(lua_State*);
    LuaNumber(*version)(lua_State*);
    int(*getglobal)(lua_State*,const char*);
    void(*setglobal)(lua_State*,const char*);
    int(*gettop)(lua_State*);
    void(*settop)(lua_State*,int);
    int(*type)(lua_State*,int);
    int(*checkstack)(lua_State*,int);
    void(*pushnil)(lua_State*);
    void(*pushboolean)(lua_State*,int);
    void(*pushinteger)(lua_State*,LuaInteger);
    void(*pushnumber)(lua_State*,LuaNumber);
    const char*(*pushlstring)(lua_State*,const char*,std::size_t);
    void(*pushcclosure)(lua_State*,LuaCFunction,int);
    int(*toboolean)(lua_State*,int);
    LuaInteger(*tointegerx)(lua_State*,int,int*);
    LuaNumber(*tonumberx)(lua_State*,int,int*);
    const char*(*tolstring)(lua_State*,int,std::size_t*);
    void(*callk)(lua_State*,int,int,LuaContext,LuaKFunction);
    int(*pcallk)(lua_State*,int,int,int,LuaContext,LuaKFunction);
    void(*sethook)(lua_State*,LuaHook,int,int);
    int(*error)(lua_State*);
    int(*lerror)(lua_State*,const char*,...);
    int(*loadfilex)(lua_State*,const char*,const char*);
    void(*requiref)(lua_State*,const char*,LuaCFunction,int);
    LuaCFunction base,math,table,string;
    explicit Api(const SharedLibrary& lib){
        // This 5.4-only symbol must exist before calling version(), whose ABI differs in 5.3.
        (void)lib.symbol<void*(*)(lua_State*,std::size_t,int)>("lua_newuserdatauv");
#define LOAD(field,symname) field=lib.symbol<decltype(field)>(symname)
        LOAD(newstate,"lua_newstate"); LOAD(close,"lua_close"); LOAD(version,"lua_version");
        LOAD(getglobal,"lua_getglobal"); LOAD(setglobal,"lua_setglobal"); LOAD(gettop,"lua_gettop");
        LOAD(settop,"lua_settop"); LOAD(type,"lua_type"); LOAD(checkstack,"lua_checkstack");
        LOAD(pushnil,"lua_pushnil"); LOAD(pushboolean,"lua_pushboolean"); LOAD(pushinteger,"lua_pushinteger");
        LOAD(pushnumber,"lua_pushnumber"); LOAD(pushlstring,"lua_pushlstring"); LOAD(pushcclosure,"lua_pushcclosure");
        LOAD(toboolean,"lua_toboolean"); LOAD(tointegerx,"lua_tointegerx"); LOAD(tonumberx,"lua_tonumberx");
        LOAD(tolstring,"lua_tolstring"); LOAD(callk,"lua_callk"); LOAD(pcallk,"lua_pcallk"); LOAD(sethook,"lua_sethook");
        LOAD(error,"lua_error"); LOAD(lerror,"luaL_error"); LOAD(loadfilex,"luaL_loadfilex"); LOAD(requiref,"luaL_requiref");
        LOAD(base,"luaopen_base"); LOAD(math,"luaopen_math"); LOAD(table,"luaopen_table"); LOAD(string,"luaopen_string");
#undef LOAD
        if(version(nullptr)!=504.0)throw std::runtime_error("Expected a standard Lua 5.4 runtime");
    }
};
struct Memory {
    std::size_t used=0;
    static constexpr std::size_t limit=16*1024*1024;
    static void* allocate(void* user,void* ptr,std::size_t oldSize,std::size_t newSize){
        auto& m=*static_cast<Memory*>(user);
        if(!ptr)oldSize=0;
        if(newSize==0){std::free(ptr);m.used-=oldSize;return nullptr;}
        if(newSize>oldSize&&newSize-oldSize>limit-m.used)return nullptr;
        void* result=std::realloc(ptr,newSize);
        if(result)m.used=m.used-oldSize+newSize;
        return result;
    }
};
class LuaRuntime final:public ScriptRuntime{
    World& world_;TimerManager& timers_;
    SharedLibrary lib_;Api api_;Memory memory_;
    lua_State* state_=nullptr;
    bool running_=false, failed_=false;
    const char* callback_=nullptr;
    const char* file_=nullptr;
    const PlayerEvent* event_=nullptr;
    const TimerFired* timer_=nullptr;
    std::optional<unsigned> spawnRequest_;
    bool spawnDecision_=false;
    const PlayerEvent* legacyChat_=nullptr;
    bool chatDecision_=false;
    // One runtime per server process in this release. All callbacks run on the server thread.
    static inline LuaRuntime* active_=nullptr;
    static void budget(lua_State* state,lua_Debug*){
        active_->api_.lerror(state,"Lua instruction budget exceeded");
    }
    static int log(lua_State* state){
        auto& self=*active_;std::size_t n=0;
        const char* s=self.api_.type(state,1)==LuaString?self.api_.tolstring(state,1,&n):nullptr;
        if(s){
            std::cout<<"[lua] ";
            for(std::size_t i=0;i<n&&i<300;++i){
                unsigned char c=static_cast<unsigned char>(s[i]);
                std::cout.put(c<32||c==127?' ':static_cast<char>(c));
            }
            std::cout<<'\n';
        }
        return 0;
    }
    static Player* player(lua_State* s){
        auto& self=*active_;int valid=0;auto id=self.api_.tointegerx(s,1,&valid);
        return valid&&id>=0&&id<static_cast<LuaInteger>(self.world_.capacity())?self.world_.getById(static_cast<unsigned>(id)):nullptr;
    }
    static int playerCount(lua_State* s){auto& a=*active_;a.api_.pushinteger(s,a.world_.count());return 1;}
    static int playerName(lua_State* s){
        auto& a=*active_;auto* p=player(s);
        if(!p)a.api_.pushnil(s);
        else a.api_.pushlstring(s,p->name.data(),p->name.size());
        return 1;
    }
    static int getPosition(lua_State* s){
        auto& a=*active_;auto* p=player(s);
        if(!p){a.api_.pushnil(s);return 1;}
        a.api_.pushnumber(s,p->position.x);a.api_.pushnumber(s,p->position.y);a.api_.pushnumber(s,p->position.z);return 3;
    }
    static int setPosition(lua_State* s){
        auto& a=*active_;auto* p=player(s);
        int xok=0,yok=0,zok=0;
        double x=a.api_.tonumberx(s,2,&xok),y=a.api_.tonumberx(s,3,&yok),z=a.api_.tonumberx(s,4,&zok);
        bool valid=p&&xok&&yok&&zok&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z)&&std::abs(x)<=20000&&std::abs(y)<=20000&&std::abs(z)<=20000;
        bool ok=valid&&a.world_.setPosition(p->id,{static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)},false);
        a.api_.pushboolean(s,ok);return 1;
    }
    static bool unsignedArg(lua_State* s,int index,unsigned& result){
        int ok=0;auto n=active_->api_.tointegerx(s,index,&ok);
        if(!ok||n<0||n>std::numeric_limits<unsigned>::max())return false;
        result=static_cast<unsigned>(n);return true;
    }
    static bool readVector(lua_State* s,int index,Position& result,float max){
        int a=0,b=0,c=0;
        double x=active_->api_.tonumberx(s,index,&a),y=active_->api_.tonumberx(s,index+1,&b),z=active_->api_.tonumberx(s,index+2,&c);
        if(!a||!b||!c||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(z)||std::abs(x)>max||std::abs(y)>max||std::abs(z)>max)return false;
        result={static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)};return true;
    }
    static int boolean(lua_State* s,bool val){active_->api_.pushboolean(s,val);return 1;}
    static int integer(lua_State* s,LuaInteger val){active_->api_.pushinteger(s,val);return 1;}
    static int vector(lua_State* s,const Position* pos){
        if(!pos){active_->api_.pushnil(s);return 1;}
        active_->api_.pushnumber(s,pos->x);active_->api_.pushnumber(s,pos->y);active_->api_.pushnumber(s,pos->z);return 3;
    }
    static int maxPlayers(lua_State* s){return integer(s,active_->world_.capacity());}
    static int connected(lua_State* s){return boolean(s,player(s)!=nullptr);}
    static int createVehicle(lua_State* s){
        unsigned model=0;Position pos{};int a=0,b=0,c=0;
        double angle=active_->api_.tonumberx(s,5,&a);
        auto c1=active_->api_.tointegerx(s,6,&b),c2=active_->api_.tointegerx(s,7,&c);
        unsigned id=0;int delay=-1;bool siren=false;
        auto argc=active_->api_.gettop(s);
        if(argc>9||(argc>=8&&!signedArg(s,8,delay))||(argc>=9&&active_->api_.type(s,9)!=LuaBoolean))return integer(s,0);
        if(argc>=9)siren=active_->api_.toboolean(s,9)!=0;
        if(unsignedArg(s,1,model)&&readVector(s,2,pos,20000)&&a&&b&&c&&std::isfinite(angle)&&std::abs(angle)<=360&&c1>=-1&&c1<=255&&c2>=-1&&c2<=255){
            try{id=active_->world_.entities().createVehicle(model,pos,static_cast<float>(angle),static_cast<int>(c1),static_cast<int>(c2),delay,siren);}catch(...){}
        }
        return integer(s,id);
    }
    static int createObject(lua_State* s){
        unsigned model=0,id=0;Position pos{},rot{};float drawDistance=0;
        auto argc=active_->api_.gettop(s);if(argc>8||(argc==8&&!floatArg(s,8,drawDistance)))return integer(s,0);
        if(unsignedArg(s,1,model)&&readVector(s,2,pos,20000)&&readVector(s,5,rot,360)){
            try{id=active_->world_.entities().createObject(model,pos,rot,drawDistance);}catch(...){}
        }
        return integer(s,id);
    }
    static Vehicle* vehicle(lua_State* s){unsigned id=0;return unsignedArg(s,1,id)?active_->world_.entities().vehicle(id):nullptr;}
    static Object* object(lua_State* s){unsigned id=0;return unsignedArg(s,1,id)?active_->world_.entities().object(id):nullptr;}
    static int destroyVehicle(lua_State* s){unsigned id=0;return boolean(s,unsignedArg(s,1,id)&&active_->world_.destroyVehicle(id));}
    static int destroyObject(lua_State* s){unsigned id=0;return boolean(s,unsignedArg(s,1,id)&&active_->world_.entities().eraseObject(id));}
    static int validVehicle(lua_State* s){return boolean(s,vehicle(s)!=nullptr);}
    static int validObject(lua_State* s){return boolean(s,object(s)!=nullptr);}
    static int getVehiclePos(lua_State* s){auto* v=vehicle(s);return vector(s,v?&v->position:nullptr);}
    static int getObjectPos(lua_State* s){auto* o=object(s);return vector(s,o?&o->position:nullptr);}
    template<bool(World::*Fn)(unsigned,Position)>
    static int setEntityPos(lua_State* s){unsigned id=0;Position pos{};return boolean(s,unsignedArg(s,1,id)&&readVector(s,2,pos,20000)&&(active_->world_.*Fn)(id,pos));}
    template<bool(World::*Fn)(unsigned,unsigned)>
    static int setDimension(lua_State* s){unsigned id=0,value=0;return boolean(s,unsignedArg(s,1,id)&&unsignedArg(s,2,value)&&(active_->world_.*Fn)(id,value));}
    template<auto Accessor,bool Interior>
    static int getDimension(lua_State* s){auto* e=Accessor(s);if(!e){active_->api_.pushnil(s);return 1;}return integer(s,Interior?e->dimension.interior:e->dimension.world);}
    static int playerVehicle(lua_State* s){auto* p=player(s);return integer(s,p?p->vehicleId:0);}
    static int driver(lua_State* s){auto* v=vehicle(s);return integer(s,v?v->driver:-1);}
    static int putInVehicle(lua_State* s){unsigned id=0,vid=0,seat=0;return boolean(s,unsignedArg(s,1,id)&&unsignedArg(s,2,vid)&&unsignedArg(s,3,seat)&&active_->world_.enterVehicle(id,vid,false,seat));}
    static int removeFromVehicle(lua_State* s){unsigned id=0;return boolean(s,unsignedArg(s,1,id)&&active_->world_.exitVehicle(id,false));}
    static bool signedArg(lua_State* s,int index,int& out){int ok=0;auto v=active_->api_.tointegerx(s,index,&ok);if(!ok||v<std::numeric_limits<int>::min()||v>std::numeric_limits<int>::max())return false;out=static_cast<int>(v);return true;}
    static bool floatArg(lua_State* s,int index,float& out){int ok=0;auto v=active_->api_.tonumberx(s,index,&ok);if(!ok||!std::isfinite(v)||std::abs(v)>1000000)return false;out=static_cast<float>(v);return true;}
    static std::optional<std::string> textArg(lua_State* s,int index,std::size_t limit){if(active_->api_.type(s,index)!=LuaString)return {};std::size_t n=0;auto* v=active_->api_.tolstring(s,index,&n);if(!v||n>limit)return {};return std::string(v,n);}
    static int ngSetPlayerHealth(lua_State* s){auto* p=player(s);float v;return boolean(s,p&&floatArg(s,2,v)&&active_->world_.setHealth(p->id,v));}
    static int ngGetPlayerHealth(lua_State* s){auto* p=player(s);if(!p)active_->api_.pushnil(s);else active_->api_.pushnumber(s,p->game.health);return 1;}
    static int ngSetPlayerArmour(lua_State* s){auto* p=player(s);float v;return boolean(s,p&&floatArg(s,2,v)&&active_->world_.setArmour(p->id,v));}
    static int ngGetPlayerArmour(lua_State* s){auto* p=player(s);if(!p)active_->api_.pushnil(s);else active_->api_.pushnumber(s,p->game.armour);return 1;}
    static int ngSetPlayerFacingAngle(lua_State* s){auto* p=player(s);float v;return boolean(s,p&&floatArg(s,2,v)&&active_->world_.setAngle(p->id,v));}
    static int ngGetPlayerFacingAngle(lua_State* s){auto* p=player(s);if(!p)active_->api_.pushnil(s);else active_->api_.pushnumber(s,p->game.angle);return 1;}
    static int ngSetPlayerSkin(lua_State* s){auto* p=player(s);unsigned v;return boolean(s,p&&unsignedArg(s,2,v)&&active_->world_.setSkin(p->id,v));}
    static int ngGetPlayerSkin(lua_State* s){auto* p=player(s);if(!p){active_->api_.pushnil(s);return 1;}return integer(s,p->game.skin);}
    static int ngSetPlayerColor(lua_State* s){auto* p=player(s);unsigned v;return boolean(s,p&&unsignedArg(s,2,v)&&active_->world_.setColor(p->id,v));}
    static int ngGetPlayerColor(lua_State* s){auto* p=player(s);if(!p){active_->api_.pushnil(s);return 1;}return integer(s,p->game.color);}
    static int ngSetPlayerScore(lua_State* s){auto* p=player(s);int v;return boolean(s,p&&signedArg(s,2,v)&&active_->world_.setScore(p->id,v));}
    static int ngGetPlayerScore(lua_State* s){auto* p=player(s);if(!p){active_->api_.pushnil(s);return 1;}return integer(s,p->game.score);}
    static int ngGivePlayerMoney(lua_State* s){auto* pl=player(s);int v2=0;return boolean(s,pl&&signedArg(s,2,v2)&&active_->world_.giveMoney(pl->id, v2));}
    static int ngResetPlayerMoney(lua_State* s){auto* pl=player(s);return boolean(s,pl&&active_->world_.resetMoney(pl->id));}
    static int ngTogglePlayerControllable(lua_State* s){auto* pl=player(s);bool v2=active_->api_.toboolean(s,2)!=0;return boolean(s,pl&&active_->api_.type(s,2)==LuaBoolean&&active_->world_.setControllable(pl->id, v2));}
    static int ngSpawnPlayer(lua_State* s){auto* pl=player(s);return boolean(s,pl&&active_->world_.spawn(pl->id));}
    static int ngGivePlayerWeapon(lua_State* s){auto* pl=player(s);unsigned v2=0;unsigned v3=0;return boolean(s,pl&&unsignedArg(s,2,v2)&&unsignedArg(s,3,v3)&&active_->world_.giveWeapon(pl->id, v2, v3));}
    static int ngSetPlayerArmedWeapon(lua_State* s){auto* pl=player(s);unsigned v2=0;return boolean(s,pl&&unsignedArg(s,2,v2)&&active_->world_.selectWeapon(pl->id, v2));}
    static int ngResetPlayerWeapons(lua_State* s){auto* pl=player(s);return boolean(s,pl&&active_->world_.resetWeapons(pl->id));}
    static int ngEngineDamagePlayer(lua_State* s){auto* pl=player(s);unsigned v2=0;float v3=0;return boolean(s,pl&&unsignedArg(s,2,v2)&&floatArg(s,3,v3)&&active_->world_.damage(pl->id, v2, v3, false));}
    static int ngEngineSetSpawn(lua_State* s){auto* pl=player(s);unsigned v2=0;float v3=0;float v4=0;float v5=0;float v6=0;return boolean(s,pl&&unsignedArg(s,2,v2)&&floatArg(s,3,v3)&&floatArg(s,4,v4)&&floatArg(s,5,v5)&&floatArg(s,6,v6)&&active_->world_.setSpawn(pl->id, v2, {v3, v4, v5}, v6));}
    static int ngEngineMessage(lua_State* s){auto* pl=player(s);auto v2=textArg(s,2,200);return boolean(s,pl&&v2&&active_->world_.message(pl->id, *v2));}
    static int ngEngineShowDialog(lua_State* s){auto* pl=player(s);unsigned v2=0;auto v3=textArg(s,3,64);auto v4=textArg(s,4,320);return boolean(s,pl&&unsignedArg(s,2,v2)&&v3&&v4&&active_->world_.showDialog(pl->id, v2, *v3, *v4));}
    static int ngEngineSetHUD(lua_State* s){auto* pl=player(s);unsigned v2=0;float v3=0;float v4=0;auto v5=textArg(s,5,120);return boolean(s,pl&&unsignedArg(s,2,v2)&&floatArg(s,3,v3)&&floatArg(s,4,v4)&&v5&&active_->world_.setHud(pl->id, v2, v3, v4, *v5));}
    static int ngEngineRemoveHUD(lua_State* s){auto* pl=player(s);unsigned v2=0;return boolean(s,pl&&unsignedArg(s,2,v2)&&active_->world_.removeHud(pl->id, v2));}
    static int ngGetPlayerMoney(lua_State* s){auto* pl=player(s);return integer(s,pl?pl->game.money:0);}
    static int ngGetPlayerWeapon(lua_State* s){auto* pl=player(s);return integer(s,pl?pl->game.weapon:0);}
    static int ngIsPlayerAlive(lua_State* s){auto* pl=player(s);return boolean(s,pl?pl->game.alive:0);}
    static int ngGetPlayerAmmo(lua_State* s){auto* p=player(s);if(!p||!p->game.weapons.contains(p->game.weapon))return integer(s,0);return integer(s,p->game.weapons.at(p->game.weapon));}
    static int ngStoreSet(lua_State* s){auto k=textArg(s,1,96),v=textArg(s,2,512);return boolean(s,k&&v&&active_->world_.storage().set(*k,*v));}
    static int ngStoreGet(lua_State* s){auto k=textArg(s,1,96);auto v=k?active_->world_.storage().get(*k):std::nullopt;if(!v)active_->api_.pushnil(s);else active_->api_.pushlstring(s,v->data(),v->size());return 1;}
    static int ngStoreDelete(lua_State* s){auto k=textArg(s,1,96);return boolean(s,k&&active_->world_.storage().erase(*k));}
    #include "lua_compat.inc"
    #include "lua_streamer.inc"
    #include "lua_scene.inc"
    #include "lua_mobility.inc"
    static int setTimer(lua_State* s){
        auto& a=*active_;int ok=0;std::size_t n=0;
        const char* cb=a.api_.type(s,1)==LuaString?a.api_.tolstring(s,1,&n):nullptr;
        auto ms=a.api_.tointegerx(s,2,&ok);
        bool repeat=a.api_.toboolean(s,3)!=0;
        uint32_t id=0;
        if(cb&&n&&n<=64&&ok&&ms>=25&&ms<=86400000&&a.api_.type(s,3)==LuaBoolean){
            try{id=a.timers_.add(std::string(cb,n),static_cast<unsigned>(ms),repeat,Clock::now());}
            catch(...){id=0;}
        }
        a.api_.pushinteger(s,id);return 1;
    }
    static int killTimer(lua_State* s){
        auto& a=*active_;int ok=0;auto id=a.api_.tointegerx(s,1,&ok);
        bool result=ok&&id>0&&id<=std::numeric_limits<uint32_t>::max()&&a.timers_.cancel(static_cast<uint32_t>(id));
        a.api_.pushboolean(s,result);return 1;
    }
    void reg(const char* name,LuaCFunction fn){api_.pushcclosure(state_,fn,0);api_.setglobal(state_,name);}
    static int load(lua_State* state){
        auto& a=*active_;
        a.api_.requiref(state,"_G",a.api_.base,1);a.api_.settop(state,0);
        a.api_.requiref(state,"math",a.api_.math,1);a.api_.settop(state,0);
        a.api_.requiref(state,"table",a.api_.table,1);a.api_.settop(state,0);
        a.api_.requiref(state,"string",a.api_.string,1);a.api_.settop(state,0);
        // No filesystem, network, debug, os, package, coroutine or protected-call primitives.
        // Still a trusted-script runtime, not a security sandbox.
        const char* const blocked[]={"dofile","loadfile","load","collectgarbage","pcall","xpcall","setmetatable","getmetatable","rawset","print","warn"};
        for(auto name:blocked){a.api_.pushnil(state);a.api_.setglobal(state,name);}
        a.reg("EngineLog",log);a.reg("GetPlayerCount",playerCount);a.reg("GetPlayerName",playerName);
        a.reg("GetPlayerPos",getPosition);a.reg("SetPlayerPos",setPosition);a.reg("SetTimer",setTimer);a.reg("KillTimer",killTimer);
        a.reg("GetMaxPlayers",maxPlayers);a.reg("IsPlayerConnected",connected);
        a.reg("CreateVehicle",createVehicle);a.reg("AddStaticVehicle",createVehicle);a.reg("AddStaticVehicleEx",createVehicle);a.reg("DestroyVehicle",destroyVehicle);a.reg("IsValidVehicle",validVehicle);a.reg("GetVehiclePos",getVehiclePos);a.reg("SetVehiclePos",setEntityPos<&World::setVehiclePosition>);
        a.reg("CreateObject",createObject);a.reg("DestroyObject",destroyObject);a.reg("IsValidObject",validObject);a.reg("GetObjectPos",getObjectPos);a.reg("SetObjectPos",setEntityPos<&World::setObjectPosition>);
        a.reg("SetPlayerVirtualWorld",setDimension<&World::setPlayerWorld>);a.reg("SetPlayerInterior",setDimension<&World::setPlayerInterior>);
        a.reg("GetPlayerVirtualWorld",getDimension<player,false>);a.reg("GetPlayerInterior",getDimension<player,true>);
        a.reg("SetVehicleVirtualWorld",setDimension<&World::setVehicleWorld>);a.reg("LinkVehicleToInterior",setDimension<&World::setVehicleInterior>);
        a.reg("GetVehicleVirtualWorld",getDimension<vehicle,false>);a.reg("GetVehicleInterior",getDimension<vehicle,true>);
        a.reg("SetObjectVirtualWorld",setDimension<&World::setObjectWorld>);a.reg("SetObjectInterior",setDimension<&World::setObjectInterior>);
        a.reg("GetObjectVirtualWorld",getDimension<object,false>);a.reg("GetObjectInterior",getDimension<object,true>);
        a.reg("GetPlayerVehicleID",playerVehicle);a.reg("GetVehicleDriver",driver);a.reg("PutPlayerInVehicle",putInVehicle);a.reg("RemovePlayerFromVehicle",removeFromVehicle);
        a.reg("SetPlayerHealth",ngSetPlayerHealth);
        a.reg("GetPlayerHealth",ngGetPlayerHealth);
        a.reg("SetPlayerArmour",ngSetPlayerArmour);
        a.reg("GetPlayerArmour",ngGetPlayerArmour);
        a.reg("SetPlayerFacingAngle",ngSetPlayerFacingAngle);
        a.reg("GetPlayerFacingAngle",ngGetPlayerFacingAngle);
        a.reg("SetPlayerSkin",ngSetPlayerSkin);
        a.reg("GetPlayerSkin",ngGetPlayerSkin);
        a.reg("SetPlayerColor",ngSetPlayerColor);
        a.reg("GetPlayerColor",ngGetPlayerColor);
        a.reg("SetPlayerScore",ngSetPlayerScore);
        a.reg("GetPlayerScore",ngGetPlayerScore);
        a.reg("GivePlayerMoney",ngGivePlayerMoney);
        a.reg("ResetPlayerMoney",ngResetPlayerMoney);
        a.reg("TogglePlayerControllable",ngTogglePlayerControllable);
        a.reg("SpawnPlayer",ngSpawnPlayer);
        a.reg("GivePlayerWeapon",ngGivePlayerWeapon);
        a.reg("SetPlayerArmedWeapon",ngSetPlayerArmedWeapon);
        a.reg("ResetPlayerWeapons",ngResetPlayerWeapons);
        a.reg("EngineDamagePlayer",ngEngineDamagePlayer);
        a.reg("EngineSetSpawn",ngEngineSetSpawn);
        a.reg("EngineMessage",ngEngineMessage);
        a.reg("EngineShowDialog",ngEngineShowDialog);
        a.reg("EngineSetHUD",ngEngineSetHUD);
        a.reg("EngineRemoveHUD",ngEngineRemoveHUD);
        a.reg("GetPlayerMoney",ngGetPlayerMoney);
        a.reg("GetPlayerWeapon",ngGetPlayerWeapon);
        a.reg("IsPlayerAlive",ngIsPlayerAlive);
        a.reg("GetPlayerAmmo",ngGetPlayerAmmo);
        a.reg("StoreSet",ngStoreSet);
        a.reg("StoreGet",ngStoreGet);
        a.reg("StoreDelete",ngStoreDelete);
        a.reg("GetPlayerVehicleSeat",luaMobSeat);
        a.reg("NexusSetVehicleSeatCount",luaMobSeats);
        a.reg("SetVehicleVelocity",luaMobSetVelocity);
        a.reg("GetVehicleVelocity",luaMobGetVelocity);
        a.reg("SetVehicleParamsEx",luaMobSetParams);
        a.reg("GetVehicleParamsEx",luaMobGetParams);
        a.reg("SetVehicleNumberPlate",luaMobSetPlate);
        a.reg("GetVehicleNumberPlate",luaMobGetPlate);
        a.reg("GetWeaponSlot",luaMobWeaponSlot);
        a.reg("GetPlayerWeaponData",luaMobWeaponData);
        a.reg("SetPlayerSpecialAction",luaMobSetAction);
        a.reg("GetPlayerSpecialAction",luaMobGetAction);
        a.reg("CreatePickup",luaScenePickup);
        a.reg("DestroyPickup",luaSceneDestroy<DynamicKind::Pickup>);
        a.reg("Create3DTextLabel",luaSceneLabel);
        a.reg("Delete3DTextLabel",luaSceneDestroy<DynamicKind::Label>);
        a.reg("Update3DTextLabelText",luaSceneUpdateLabel);
        a.reg("SetPlayerCheckpoint",luaSceneCheckpoint);
        a.reg("DisablePlayerCheckpoint",luaSceneCPAction<true>);
        a.reg("IsPlayerInCheckpoint",luaSceneCPAction<false>);
        a.reg("SetPlayerMapIcon",luaSceneMapIcon);
        a.reg("RemovePlayerMapIcon",luaSceneRemoveMapIcon);
        a.reg("GameTextForPlayer",luaSceneGameText<false>);
        a.reg("GameTextForAll",luaSceneGameText<true>);
        a.reg("CreateDynamicObject",luaDynObject);
        a.reg("CreateDynamicPickup",luaDynPickup);
        a.reg("CreateDynamic3DTextLabel",luaDynLabel);
        a.reg("CreateDynamicCP",luaDynCP);
        a.reg("GetDynamicObjectPos",luaDynGetVector<false>);
        a.reg("GetDynamicObjectRot",luaDynGetVector<true>);
        a.reg("SetDynamicObjectPos",luaDynSetVector<false>);
        a.reg("SetDynamicObjectRot",luaDynSetVector<true>);
        a.reg("UpdateDynamic3DTextLabelText",luaDynUpdateLabel);
        a.reg("Streamer_IsItemVisible",luaDynVisible);
        a.reg("IsPlayerInDynamicCP",luaDynInsideCP);
        a.reg("NexusSetDynamicItemPosition",luaDynSetPositionAny);
        a.reg("NexusGetDynamicItemPosition",luaDynGetPositionAny);
        a.reg("NexusSetDynamicItemScope",luaDynSetScope);
        a.reg("NexusGetDynamicItemScope",luaDynGetScope);
        a.reg("NexusSetDynamicItemStreamDistance",luaDynSetDistance);
        a.reg("NexusGetDynamicItemStreamDistance",luaDynGetDistance);
        a.reg("NexusCountVisibleDynamicItems",luaDynCountVisible);
        a.reg("IsValidDynamicObject",luaDynValid<DynamicKind::Object>);
        a.reg("DestroyDynamicObject",luaDynDestroy<DynamicKind::Object>);
        a.reg("IsValidDynamicPickup",luaDynValid<DynamicKind::Pickup>);
        a.reg("DestroyDynamicPickup",luaDynDestroy<DynamicKind::Pickup>);
        a.reg("IsValidDynamic3DTextLabel",luaDynValid<DynamicKind::Label>);
        a.reg("DestroyDynamic3DTextLabel",luaDynDestroy<DynamicKind::Label>);
        a.reg("IsValidDynamicCP",luaDynValid<DynamicKind::Checkpoint>);
        a.reg("DestroyDynamicCP",luaDynDestroy<DynamicKind::Checkpoint>);
        a.reg("GetPlayerState",lcPlayerState);
        a.reg("IsPlayerInVehicle",lcInVehicle);
        a.reg("IsPlayerInAnyVehicle",lcAnyVehicle);
        a.reg("IsPlayerNPC",lcNpc);
        a.reg("IsPlayerInRangeOfPoint",lcRange);
        a.reg("GetPlayerDistanceFromPoint",lcDistance);
        a.reg("GetPlayerPing",lcPing);
        a.reg("GetVehicleModel",lcVehicleModel);
        a.reg("SendClientMessage",lcMessage);
        a.reg("SendClientMessageToAll",lcMessageAll);
        a.reg("ShowPlayerDialog",lcDialog);
        a.reg("GetPlayerDialogID",lcDialogId);
        a.reg("CreatePlayerTextDraw",lcCreatePTD);
        a.reg("PlayerTextDrawDestroy",lcDestroyPTD);
        a.reg("PlayerTextDrawShow",lcShowPTD<true>);
        a.reg("PlayerTextDrawHide",lcShowPTD<false>);
        a.reg("PlayerTextDrawSetString",lcSetPTDString);
        a.reg("PlayerTextDrawColor",lcPTDUint<&PlayerTextDraw::color,0xffffffffu>);
        a.reg("PlayerTextDrawBoxColor",lcPTDUint<&PlayerTextDraw::boxColor,0xffffffffu>);
        a.reg("PlayerTextDrawBackgroundColor",lcPTDUint<&PlayerTextDraw::background,0xffffffffu>);
        a.reg("PlayerTextDrawFont",lcPTDUint<&PlayerTextDraw::font,5>);
        a.reg("PlayerTextDrawAlignment",lcPTDUint<&PlayerTextDraw::align,3>);
        a.reg("PlayerTextDrawSetOutline",lcPTDUint<&PlayerTextDraw::outline,10>);
        a.reg("PlayerTextDrawSetShadow",lcPTDUint<&PlayerTextDraw::shadow,10>);
        a.reg("PlayerTextDrawUseBox",lcPTDBool<&PlayerTextDraw::box>);
        a.reg("PlayerTextDrawSetProportional",lcPTDBool<&PlayerTextDraw::proportional>);
        a.reg("PlayerTextDrawSetSelectable",lcPTDBool<&PlayerTextDraw::selectable>);
        a.reg("PlayerTextDrawLetterSize",lcPTDPair<&PlayerTextDraw::letterX,&PlayerTextDraw::letterY>);
        a.reg("PlayerTextDrawTextSize",lcPTDPair<&PlayerTextDraw::textX,&PlayerTextDraw::textY>);
        a.reg("GetVehicleZAngle",lcVehicleAngle);a.reg("SetVehicleZAngle",lcSetVehicleAngle);a.reg("SetVehicleToRespawn",lcRespawnVehicle);
        a.reg("GetVehicleHealth",lcVehicleHealth);a.reg("SetVehicleHealth",lcSetVehicleHealth);a.reg("ChangeVehicleColor",lcVehicleColor);
        if(a.api_.loadfilex(state,a.file_,"t")!=LuaOk)return a.api_.error(state);
        a.api_.callk(state,0,0,0,nullptr);return 0;
    }
    static int invoke(lua_State* state){
        auto& a=*active_;auto& api=a.api_;
        const int kind=api.getglobal(state,a.callback_);
        if(kind!=LuaFunction){
            if(a.spawnRequest_)a.spawnDecision_=kind==LuaNil;
            if(a.legacyChat_)a.chatDecision_=kind==LuaNil&&a.legacyChat_->type==EventType::Text;
            return 0; // Optional callback.
        }
        if(a.spawnRequest_){
            api.pushinteger(state,*a.spawnRequest_);
            api.callk(state,1,1,0,nullptr);
            const int resultType=api.type(state,-1);
            if(resultType==LuaBoolean)a.spawnDecision_=api.toboolean(state,-1)!=0;
            else if(resultType==LuaNumberType){
                int valid=0;const auto value=api.tointegerx(state,-1,&valid);
                a.spawnDecision_=valid&&value!=0;
            }else a.spawnDecision_=false;
            return 0;
        }
        if(a.legacyChat_){
            const auto& e=*a.legacyChat_;
            api.pushinteger(state,e.playerId);
            api.pushlstring(state,e.detail.data(),e.detail.size());
            api.callk(state,2,1,0,nullptr);
            const int type=api.type(state,-1);
            // Lua callbacks with no explicit return historically act as
            // notifications: allow text / consider a present command handled.
            if(type==LuaNil)a.chatDecision_=true;
            else if(type==LuaBoolean)a.chatDecision_=api.toboolean(state,-1)!=0;
            else if(type==LuaNumberType){
                int valid=0;auto value=api.tointegerx(state,-1,&valid);
                a.chatDecision_=valid&&value!=0;
            }else a.chatDecision_=false;
            return 0;
        }
        int nargs=0;
        if(a.event_){
            const auto& e=*a.event_;
            api.pushinteger(state,e.playerId);nargs=1;
            switch(e.type){
            case EventType::Connect:
                api.pushlstring(state,e.name.data(),e.name.size());nargs=2;break;
            case EventType::Disconnect:
                api.pushlstring(state,e.detail.data(),e.detail.size());
                api.pushlstring(state,e.name.data(),e.name.size());nargs=3;break;
            case EventType::Position:
                api.pushnumber(state,e.position.x);api.pushnumber(state,e.position.y);api.pushnumber(state,e.position.z);nargs=4;break;
            case EventType::EnterDynamicCP:
            case EventType::LeaveDynamicCP:
            case EventType::StaticPickup:
            case EventType::DynamicPickup:
            case EventType::ExitVehicle:
                api.pushinteger(state,e.entityId);nargs=2;break;
            case EventType::EnterVehicle:api.pushinteger(state,e.entityId);api.pushboolean(state,e.response!=0);nargs=3;break;
            case EventType::EnterCheckpoint:case EventType::LeaveCheckpoint:
            case EventType::Spawn:case EventType::Save:break;
            case EventType::Death:api.pushinteger(state,e.entityId);nargs=2;break;
            case EventType::Damage:api.pushinteger(state,e.entityId);api.pushnumber(state,e.amount);nargs=3;break;
            case EventType::LegacyDialogResponse:api.pushinteger(state,e.entityId);api.pushinteger(state,e.response);api.pushinteger(state,e.listitem);api.pushlstring(state,e.detail.data(),e.detail.size());nargs=5;break;
            case EventType::DialogResponse:api.pushinteger(state,e.entityId);api.pushinteger(state,e.response);api.pushlstring(state,e.detail.data(),e.detail.size());nargs=4;break;
            case EventType::Command:
            case EventType::Text:
                api.pushlstring(state,e.detail.data(),e.detail.size());nargs=2;break;
            }
        }else if(a.timer_){api.pushinteger(state,a.timer_->id);nargs=1;}
        api.callk(state,nargs,0,0,nullptr);
        return 0;
    }
    bool protect(LuaCFunction fn,const char* label){
        if(!api_.checkstack(state_,8))return false;
        api_.pushcclosure(state_,fn,0);
        api_.sethook(state_,budget,LuaMaskCount,100000);
        const int result=api_.pcallk(state_,0,0,0,0,nullptr);
        api_.sethook(state_,nullptr,0,0);
        if(result!=LuaOk){
            const char* error=api_.type(state_,-1)==LuaString?api_.tolstring(state_,-1,nullptr):nullptr;
            std::cerr<<"[lua] "<<label<<": "<<(error?error:"Lua error")<<'\n';
            api_.settop(state_,0);
            return false;
        }
        api_.settop(state_,0);return true;
    }
    bool callback(const char* name){
        if(!running_)return false;
        callback_=name;
        bool ok=protect(invoke,name);
        callback_=nullptr;
        if(!ok){
            running_=false;failed_=true;timers_.clear();
            std::cerr<<"[lua] Gamemode disabled after callback failure\n";
        }
        return ok;
    }
public:
    LuaRuntime(World& world,TimerManager& timers,const std::string& lib):world_(world),timers_(timers),lib_(lib),api_(lib_){}
    ~LuaRuntime()override{stop();}
    const char* name()const override{return "Lua 5.4";}
    bool running()const override{return running_;}
    void start(const std::string& script)override{
        if(active_||state_)throw std::runtime_error("Only one Lua runtime may be active");
        active_=this;
        state_=api_.newstate(Memory::allocate,&memory_);
        if(!state_){active_=nullptr;throw std::runtime_error("Could not create Lua state");}
        file_=script.c_str();running_=true;failed_=false;
        bool loaded=protect(load,"load");file_=nullptr;
        if(!loaded||!callback("OnGameModeInit")){
            failed_=true;stop();throw std::runtime_error("Lua gamemode initialization failed: "+script);
        }
        std::cout<<"[script] Lua 5.4 gamemode loaded: "<<script<<'\n';
    }
    bool requestSpawn(unsigned playerId)override{
        spawnRequest_=playerId;spawnDecision_=false;
        const bool ok=callback("OnPlayerRequestSpawn");
        spawnRequest_.reset();
        return ok&&spawnDecision_;
    }
    bool legacyChat(const PlayerEvent& e)override{
        legacyChat_=&e;chatDecision_=false;
        const bool ok=callback(e.type==EventType::Command?"OnPlayerCommandText":"OnPlayerText");
        legacyChat_=nullptr;
        return ok&&chatDecision_;
    }
    void event(const PlayerEvent& e)override{
        event_=&e;
        switch(e.type){
            case EventType::EnterDynamicCP:callback("OnPlayerEnterDynamicCP");break;
            case EventType::LeaveDynamicCP:callback("OnPlayerLeaveDynamicCP");break;
            case EventType::StaticPickup:callback("OnPlayerPickUpPickup");break;
            case EventType::EnterCheckpoint:callback("OnPlayerEnterCheckpoint");break;
            case EventType::LeaveCheckpoint:callback("OnPlayerLeaveCheckpoint");break;
            case EventType::DynamicPickup:callback("OnPlayerPickUpDynamicPickup");break;
            case EventType::Connect:callback("OnPlayerConnect");break;
            case EventType::Disconnect:callback("OnPlayerDisconnect");break;
            case EventType::Position:callback("OnPlayerPosition");break;
            case EventType::Spawn:callback("OnPlayerSpawn");break;
            case EventType::Save:callback("OnPlayerSave");break;
            case EventType::Death:callback("OnPlayerDeath");break;
            case EventType::Damage:callback("OnPlayerDamage");break;
            case EventType::Command:callback("OnPlayerCommandText");break;
            case EventType::LegacyDialogResponse:callback("OnDialogResponse");break;
            case EventType::DialogResponse:callback("OnEngineDialogResponse");break;
            case EventType::Text:callback("OnPlayerText");break;
            case EventType::EnterVehicle:callback("OnPlayerEnterVehicle");break;
            case EventType::ExitVehicle:callback("OnPlayerExitVehicle");break;
        }
        event_=nullptr;
    }
    void timer(const TimerFired& t)override{timer_=&t;callback(t.callback.c_str());timer_=nullptr;}
    void stop()override{
        if(!state_)return;
        if(running_&&!failed_)callback("OnGameModeExit");
        running_=false;timers_.clear();
        api_.close(state_);state_=nullptr;active_=nullptr;
    }
};
}
std::unique_ptr<ScriptRuntime> makeLuaRuntime(World& world,TimerManager& timers,const std::string& library){
    return std::make_unique<LuaRuntime>(world,timers,library);
}
}
