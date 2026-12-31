#include "engine/scripting/runtime.hpp"
#include "amx.h"
#include "engine/mysql.hpp"
#include <map>
#include <array>
#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <variant>
#include <span>
#include <cmath>
#include <charconv>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <locale>
#include <cctype>
#include <vector>

static_assert(sizeof(cell)==4,"The experimental Pawn runtime uses 32-bit cells");
static_assert(std::endian::native==std::endian::little,"AMX loader currently supports little endian targets");
namespace {
constexpr long RuntimeTag=0x454e4731; // ENG1
constexpr long BudgetTag=0x454e4732;  // ENG2
constexpr std::size_t MaxImage=16*1024*1024;
constexpr unsigned Budget=200000;
}
extern "C" int engine_amx_guard(AMX* vm){
    void* ptr=nullptr;
    if(amx_GetUserData(vm,BudgetTag,&ptr)!=AMX_ERR_NONE||!ptr)return 0;
    auto* remaining=static_cast<unsigned*>(ptr);
    if(!*remaining)return 0;
    --*remaining;return 1;
}
extern "C" {
extern const AMX_NATIVE_INFO core_Natives[];
extern const AMX_NATIVE_INFO float_Natives[];
}

namespace engine {
namespace {
[[noreturn]] void invalid(const char* why){throw std::runtime_error(std::string("Invalid/unsupported AMX: ")+why);}
template<class T> T read(const std::vector<unsigned char>& b,std::size_t off){
    T value{};if(off>b.size()||sizeof(T)>b.size()-off)invalid("truncated record");
    std::memcpy(&value,b.data()+off,sizeof(T));return value;
}
std::vector<unsigned char> loadImage(const std::string& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f)throw std::runtime_error("Cannot open Pawn AMX: "+path);
    auto length=f.tellg();
    if(length<static_cast<std::streamoff>(sizeof(AMX_HEADER))||length>static_cast<std::streamoff>(MaxImage))invalid("file size");
    std::vector<unsigned char> raw(static_cast<std::size_t>(length));f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(raw.data()),length))invalid("read failure");
    auto h=read<AMX_HEADER>(raw,0);
    if(h.magic!=AMX_MAGIC)invalid("not 32-bit Pawn bytecode");
    // v8 for -O0/-O1, v9 + VM version 10 for Pawn 3.10.11 -O2.
    if(!((h.file_version==8&&h.amx_version==8)||(h.file_version==9&&h.amx_version==10)))invalid("bytecode version (expected 8/8 or 9/10)");
    if(h.defsize!=sizeof(AMX_FUNCSTUBNT))invalid("definition table format");
    if(h.flags&~(AMX_FLAG_DEBUG|AMX_FLAG_COMPACT|AMX_FLAG_SLEEP|AMX_FLAG_NOCHECKS))invalid("flags");
    if(h.publics<static_cast<int>(sizeof(AMX_HEADER))||h.publics>h.natives||h.natives>h.libraries||
       h.libraries>h.pubvars||h.pubvars>h.tags||h.tags>h.nametable||h.nametable<0||
       h.cod<2||h.nametable>h.cod-2||h.dat<=h.cod||h.hea<h.dat||
       h.stp<h.hea||h.stp-h.hea<64||h.stp>static_cast<int>(MaxImage)||
       h.size<h.cod||h.size>static_cast<int>(raw.size())||
       (h.cod%4)||(h.dat%4)||(h.hea%4)||(h.stp%4))invalid("header offsets");
    if(h.cip!=-1&&(h.cip<0||h.cip>=h.dat-h.cod||h.cip%4))invalid("entry point");
    if(read<uint16_t>(raw,static_cast<std::size_t>(h.nametable))>sNAMEMAX)invalid("symbol length");
    const int tables[]={h.publics,h.natives,h.libraries,h.pubvars,h.tags,h.nametable};
    for(unsigned t=0;t<5;++t){
        if((tables[t+1]-tables[t])%h.defsize)invalid("table length");
        for(int off=tables[t];off<tables[t+1];off+=h.defsize){
            auto item=read<AMX_FUNCSTUBNT>(raw,static_cast<std::size_t>(off));
            if(item.nameofs<static_cast<unsigned>(h.nametable+2)||item.nameofs>=static_cast<unsigned>(h.cod))invalid("symbol offset");
            auto begin=raw.begin()+item.nameofs;
            auto end=raw.begin()+h.cod;
            auto nul=std::find(begin,end,0);
            if(nul==end||nul==begin||nul-begin>sNAMEMAX)invalid("symbol name");
            if(t==0&&(item.address>=static_cast<unsigned>(h.dat-h.cod)||item.address%4))invalid("public entry");
            if(t==1&&item.address!=0)invalid("prebound native");
        }
    }
    // Materialize compressed cells safely in a separate buffer. Do not rely on
    // upstream in-place expansion of unchecked data.
    std::vector<unsigned char> image(static_cast<std::size_t>(h.stp),0);
    if(h.flags&AMX_FLAG_COMPACT){
        std::copy_n(raw.begin(),h.cod,image.begin());
        std::size_t pos=static_cast<std::size_t>(h.cod),out=pos;
        const std::size_t stop=static_cast<std::size_t>(h.size);
        while(pos<stop){
            uint32_t value=0;unsigned count=0;bool sign=(raw[pos]&0x40)!=0;unsigned char byte;
            do{
                if(pos>=stop||count==5)invalid("compact cell");
                byte=raw[pos++];value=(value<<7)|(byte&0x7f);++count;
            }while(byte&0x80);
            if(sign&&count*7<32)value|=(~uint32_t{0})<<(count*7);
            if(out+sizeof(value)>static_cast<std::size_t>(h.hea))invalid("compact data overflow");
            std::memcpy(image.data()+out,&value,sizeof(value));out+=sizeof(value);
        }
        if(out!=static_cast<std::size_t>(h.hea))invalid("compact data size");
        h.flags=static_cast<int16_t>(h.flags&~AMX_FLAG_COMPACT);
        h.size=h.hea;
        std::memcpy(image.data(),&h,sizeof(h));
    }else{
        if(h.hea!=h.size)invalid("uncompressed data size");
        std::copy_n(raw.begin(),h.size,image.begin());
    }
    return image;
}
using Arg=std::variant<cell,std::string_view>;
class PawnRuntime final:public ScriptRuntime{
    World& world_;TimerManager& timers_;
    Mysql mysql_;
    std::map<cell,unsigned> sqlOptions_;
    std::map<cell,std::shared_ptr<SqlResult>> sqlCaches_;
    std::shared_ptr<SqlResult> sqlActive_;
    cell nextSqlCache_=1;
    AMX vm_{};
    std::vector<unsigned char> image_;
    std::vector<AMX_NATIVE> dispatch_;
    bool initialized_=false,running_=false;
    unsigned remaining_=0;
    static PawnRuntime* self(AMX* vm){
        void* p=nullptr;
        if(amx_GetUserData(vm,RuntimeTag,&p)!=AMX_ERR_NONE)return nullptr;
        return static_cast<PawnRuntime*>(p);
    }
    static cell* span(AMX* vm,cell address,unsigned count){
        if(address<0||address%sizeof(cell)!=0||!count)return nullptr;
        const auto end=static_cast<uint64_t>(address)+static_cast<uint64_t>(count)*sizeof(cell);
        if(end>static_cast<uint64_t>(vm->stp)||!(end<=static_cast<uint64_t>(vm->hea)||address>=vm->stk))return nullptr;
        cell* p=nullptr;
        return amx_GetAddr(vm,address,&p)==AMX_ERR_NONE?p:nullptr;
    }
    static std::optional<std::string> stringAt(AMX* vm,cell address,unsigned maximum){
        auto* first=span(vm,address,1);if(!first)return {};
        const bool packed=static_cast<ucell>(*first)>UNPACKEDMAX;
        std::string out;out.reserve(maximum);
        for(unsigned i=0;i<=maximum;++i){
            uint64_t offset=static_cast<uint64_t>(address)+static_cast<uint64_t>(packed?i/4:i)*4;
            if(offset>static_cast<uint64_t>(std::numeric_limits<cell>::max()))return {};
            auto* p=span(vm,static_cast<cell>(offset),1);if(!p)return {};
            ucell ch=packed?(static_cast<ucell>(*p)>>(24-8*(i%4)))&255u:static_cast<ucell>(*p);
            if(!ch)return out;
            if(ch>255||i==maximum)return {};
            out.push_back(static_cast<char>(ch));
        }
        return {};
    }
    static bool argc(const cell* p,unsigned n){return p&&p[0]==static_cast<cell>(n*sizeof(cell));}
    static Player* player(AMX* vm,const cell* p){
        auto* a=self(vm);
        return a&&p[1]>=0&&static_cast<unsigned>(p[1])<a->world_.capacity()?a->world_.getById(static_cast<unsigned>(p[1])):nullptr;
    }
    static cell AMX_NATIVE_CALL log(AMX* vm,const cell* p){
        if(!argc(p,1))return 0;
        auto value=stringAt(vm,p[1],300);if(!value)return 0;
        std::cout<<"[pawn] ";
        for(unsigned char c:*value)std::cout.put(c<32||c==127?' ':static_cast<char>(c));
        std::cout<<'\n';return 1;
    }
    static cell AMX_NATIVE_CALL count(AMX* vm,const cell* p){return argc(p,0)?static_cast<cell>(self(vm)->world_.count()):0;}
    static cell AMX_NATIVE_CALL maxPlayers(AMX* vm,const cell* p){return argc(p,0)?static_cast<cell>(self(vm)->world_.capacity()):0;}
    static cell AMX_NATIVE_CALL connected(AMX* vm,const cell* p){return argc(p,1)&&player(vm,p)?1:0;}
    static cell AMX_NATIVE_CALL name(AMX* vm,const cell* p){
        if(!argc(p,3)||p[3]<1||p[3]>256)return 0;
        auto* pl=player(vm,p);auto* dest=span(vm,p[2],static_cast<unsigned>(p[3]));
        if(!pl||!dest)return 0;
        auto len=std::min(pl->name.size(),static_cast<std::size_t>(p[3]-1));
        for(std::size_t i=0;i<len;++i)dest[i]=static_cast<unsigned char>(pl->name[i]);
        dest[len]=0;return static_cast<cell>(len);
    }
    static cell AMX_NATIVE_CALL getPos(AMX* vm,const cell* p){
        if(!argc(p,4))return 0;
        auto* pl=player(vm,p);auto* x=span(vm,p[2],1);auto* y=span(vm,p[3],1);auto* z=span(vm,p[4],1);
        if(!pl||!x||!y||!z)return 0;
        *x=std::bit_cast<cell>(pl->position.x);*y=std::bit_cast<cell>(pl->position.y);*z=std::bit_cast<cell>(pl->position.z);return 1;
    }
    static cell AMX_NATIVE_CALL setPos(AMX* vm,const cell* p){
        if(!argc(p,4))return 0;
        auto* pl=player(vm,p);
        return pl&&self(vm)->world_.setPosition(pl->id,{std::bit_cast<float>(p[2]),std::bit_cast<float>(p[3]),std::bit_cast<float>(p[4])},false)?1:0;
    }
    static Position readVector(const cell* p,unsigned first){
        return {std::bit_cast<float>(p[first]),std::bit_cast<float>(p[first+1]),std::bit_cast<float>(p[first+2])};
    }
    static Vehicle* vehicle(AMX* vm,const cell* p){return p[1]>0?self(vm)->world_.entities().vehicle(static_cast<unsigned>(p[1])):nullptr;}
    static Object* object(AMX* vm,const cell* p){return p[1]>0?self(vm)->world_.entities().object(static_cast<unsigned>(p[1])):nullptr;}
    static cell AMX_NATIVE_CALL createVehicle(AMX* vm,const cell* p){
        if(nargs(p)<7||nargs(p)>9||p[1]<=0||(nargs(p)==9&&p[9]!=0&&p[9]!=1))return 0;
        return static_cast<cell>(self(vm)->world_.entities().createVehicle(static_cast<unsigned>(p[1]),readVector(p,2),std::bit_cast<float>(p[5]),p[6],p[7],nargs(p)>=8?p[8]:-1,nargs(p)==9&&p[9]));
    }
    static cell AMX_NATIVE_CALL createObject(AMX* vm,const cell* p){
        if((!argc(p,7)&&!argc(p,8))||p[1]<=0)return 0;
        return static_cast<cell>(self(vm)->world_.entities().createObject(static_cast<unsigned>(p[1]),readVector(p,2),readVector(p,5),argc(p,8)?std::bit_cast<float>(p[8]):0));
    }
    static cell AMX_NATIVE_CALL destroyVehicle(AMX* vm,const cell* p){return argc(p,1)&&p[1]>0&&self(vm)->world_.destroyVehicle(static_cast<unsigned>(p[1]));}
    static cell AMX_NATIVE_CALL destroyObject(AMX* vm,const cell* p){return argc(p,1)&&p[1]>0&&self(vm)->world_.entities().eraseObject(static_cast<unsigned>(p[1]));}
    static cell AMX_NATIVE_CALL validVehicle(AMX* vm,const cell* p){return argc(p,1)&&vehicle(vm,p);}
    static cell AMX_NATIVE_CALL validObject(AMX* vm,const cell* p){return argc(p,1)&&object(vm,p);}
    template<auto Accessor>
    static cell AMX_NATIVE_CALL getEntityPos(AMX* vm,const cell* p){
        if(!argc(p,4))return 0;
        auto* e=Accessor(vm,p);auto* x=span(vm,p[2],1);auto* y=span(vm,p[3],1);auto* z=span(vm,p[4],1);
        if(!e||!x||!y||!z)return 0;
        *x=std::bit_cast<cell>(e->position.x);*y=std::bit_cast<cell>(e->position.y);*z=std::bit_cast<cell>(e->position.z);return 1;
    }
    template<bool(World::*Fn)(unsigned,Position)>
    static cell AMX_NATIVE_CALL setEntityPos(AMX* vm,const cell* p){
        return argc(p,4)&&p[1]>0&&(self(vm)->world_.*Fn)(static_cast<unsigned>(p[1]),readVector(p,2));
    }
    template<bool(World::*Fn)(unsigned,unsigned)>
    static cell AMX_NATIVE_CALL setDimension(AMX* vm,const cell* p){
        return argc(p,2)&&p[1]>=0&&p[2]>=0&&(self(vm)->world_.*Fn)(static_cast<unsigned>(p[1]),static_cast<unsigned>(p[2]));
    }
    template<auto Accessor,bool Interior>
    static cell AMX_NATIVE_CALL getDimension(AMX* vm,const cell* p){
        if(!argc(p,1))return -1;
        auto* e=Accessor(vm,p);return e?static_cast<cell>(Interior?e->dimension.interior:e->dimension.world):-1;
    }
    static cell AMX_NATIVE_CALL playerVehicle(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl?static_cast<cell>(pl->vehicleId):0;}
    static cell AMX_NATIVE_CALL driver(AMX* vm,const cell* p){if(!argc(p,1))return -1;auto* v=vehicle(vm,p);return v?v->driver:-1;}
    static cell AMX_NATIVE_CALL putInVehicle(AMX* vm,const cell* p){return argc(p,3)&&p[1]>=0&&p[2]>0&&p[3]>=0&&self(vm)->world_.enterVehicle(static_cast<unsigned>(p[1]),static_cast<unsigned>(p[2]),false,static_cast<unsigned>(p[3]));}
    static cell AMX_NATIVE_CALL removeFromVehicle(AMX* vm,const cell* p){return argc(p,1)&&p[1]>=0&&self(vm)->world_.exitVehicle(static_cast<unsigned>(p[1]),false);}
    static cell AMX_NATIVE_CALL ngSetPlayerHealth(AMX* vm,const cell* p){return argc(p,2)&&p[1]>=0&&self(vm)->world_.setHealth(static_cast<unsigned>(p[1]),std::bit_cast<float>(p[2]));}
    static cell AMX_NATIVE_CALL ngGetPlayerHealth(AMX* vm,const cell* p){if(!argc(p,2))return 0;auto* pl=player(vm,p);auto* dst=span(vm,p[2],1);if(!pl||!dst)return 0;*dst=std::bit_cast<cell>(pl->game.health);return 1;}
    static cell AMX_NATIVE_CALL ngSetPlayerArmour(AMX* vm,const cell* p){return argc(p,2)&&p[1]>=0&&self(vm)->world_.setArmour(static_cast<unsigned>(p[1]),std::bit_cast<float>(p[2]));}
    static cell AMX_NATIVE_CALL ngGetPlayerArmour(AMX* vm,const cell* p){if(!argc(p,2))return 0;auto* pl=player(vm,p);auto* dst=span(vm,p[2],1);if(!pl||!dst)return 0;*dst=std::bit_cast<cell>(pl->game.armour);return 1;}
    static cell AMX_NATIVE_CALL ngSetPlayerFacingAngle(AMX* vm,const cell* p){return argc(p,2)&&p[1]>=0&&self(vm)->world_.setAngle(static_cast<unsigned>(p[1]),std::bit_cast<float>(p[2]));}
    static cell AMX_NATIVE_CALL ngGetPlayerFacingAngle(AMX* vm,const cell* p){if(!argc(p,2))return 0;auto* pl=player(vm,p);auto* dst=span(vm,p[2],1);if(!pl||!dst)return 0;*dst=std::bit_cast<cell>(pl->game.angle);return 1;}
    static cell AMX_NATIVE_CALL ngSetPlayerSkin(AMX* vm,const cell* p){return argc(p,2)&&p[1]>=0&&self(vm)->world_.setSkin(static_cast<unsigned>(p[1]),static_cast<unsigned>(p[2]));}
    static cell AMX_NATIVE_CALL ngGetPlayerSkin(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl?static_cast<cell>(pl->game.skin):0;}
    static cell AMX_NATIVE_CALL ngSetPlayerColor(AMX* vm,const cell* p){return argc(p,2)&&p[1]>=0&&self(vm)->world_.setColor(static_cast<unsigned>(p[1]),static_cast<unsigned>(p[2]));}
    static cell AMX_NATIVE_CALL ngGetPlayerColor(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl?std::bit_cast<cell>(pl->game.color):0;}
    static cell AMX_NATIVE_CALL ngSetPlayerScore(AMX* vm,const cell* p){return argc(p,2)&&p[1]>=0&&self(vm)->world_.setScore(static_cast<unsigned>(p[1]),p[2]);}
    static cell AMX_NATIVE_CALL ngGetPlayerScore(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl?static_cast<cell>(pl->game.score):0;}
    static cell AMX_NATIVE_CALL ngGivePlayerMoney(AMX* vm,const cell* p){if(!argc(p,2)||p[1]<0)return 0;return self(vm)->world_.giveMoney(static_cast<unsigned>(p[1]), p[2]);}
    static cell AMX_NATIVE_CALL ngResetPlayerMoney(AMX* vm,const cell* p){if(!argc(p,1)||p[1]<0)return 0;return self(vm)->world_.resetMoney(static_cast<unsigned>(p[1]));}
    static cell AMX_NATIVE_CALL ngTogglePlayerControllable(AMX* vm,const cell* p){if(!argc(p,2)||p[1]<0)return 0;return self(vm)->world_.setControllable(static_cast<unsigned>(p[1]), p[2]!=0);}
    static cell AMX_NATIVE_CALL ngSpawnPlayer(AMX* vm,const cell* p){if(!argc(p,1)||p[1]<0)return 0;return self(vm)->world_.spawn(static_cast<unsigned>(p[1]));}
    static cell AMX_NATIVE_CALL ngGivePlayerWeapon(AMX* vm,const cell* p){if(!argc(p,3)||p[1]<0)return 0;return self(vm)->world_.giveWeapon(static_cast<unsigned>(p[1]), static_cast<unsigned>(p[2]), static_cast<unsigned>(p[3]));}
    static cell AMX_NATIVE_CALL ngSetPlayerArmedWeapon(AMX* vm,const cell* p){if(!argc(p,2)||p[1]<0)return 0;return self(vm)->world_.selectWeapon(static_cast<unsigned>(p[1]), static_cast<unsigned>(p[2]));}
    static cell AMX_NATIVE_CALL ngResetPlayerWeapons(AMX* vm,const cell* p){if(!argc(p,1)||p[1]<0)return 0;return self(vm)->world_.resetWeapons(static_cast<unsigned>(p[1]));}
    static cell AMX_NATIVE_CALL ngEngineDamagePlayer(AMX* vm,const cell* p){if(!argc(p,3)||p[1]<0)return 0;return self(vm)->world_.damage(static_cast<unsigned>(p[1]), static_cast<unsigned>(p[2]), std::bit_cast<float>(p[3]), false);}
    static cell AMX_NATIVE_CALL ngEngineSetSpawn(AMX* vm,const cell* p){if(!argc(p,6)||p[1]<0)return 0;return self(vm)->world_.setSpawn(static_cast<unsigned>(p[1]), static_cast<unsigned>(p[2]), {std::bit_cast<float>(p[3]), std::bit_cast<float>(p[4]), std::bit_cast<float>(p[5])}, std::bit_cast<float>(p[6]));}
    static cell AMX_NATIVE_CALL ngEngineMessage(AMX* vm,const cell* p){if(!argc(p,2)||p[1]<0)return 0;auto t2=stringAt(vm,p[2],200);return t2&&self(vm)->world_.message(static_cast<unsigned>(p[1]), *t2);}
    static cell AMX_NATIVE_CALL ngEngineShowDialog(AMX* vm,const cell* p){if(!argc(p,4)||p[1]<0)return 0;auto t3=stringAt(vm,p[3],64);auto t4=stringAt(vm,p[4],320);return t3&&t4&&self(vm)->world_.showDialog(static_cast<unsigned>(p[1]), static_cast<unsigned>(p[2]), *t3, *t4);}
    static cell AMX_NATIVE_CALL ngEngineSetHUD(AMX* vm,const cell* p){if(!argc(p,5)||p[1]<0)return 0;auto t5=stringAt(vm,p[5],120);return t5&&self(vm)->world_.setHud(static_cast<unsigned>(p[1]), static_cast<unsigned>(p[2]), std::bit_cast<float>(p[3]), std::bit_cast<float>(p[4]), *t5);}
    static cell AMX_NATIVE_CALL ngEngineRemoveHUD(AMX* vm,const cell* p){if(!argc(p,2)||p[1]<0)return 0;return self(vm)->world_.removeHud(static_cast<unsigned>(p[1]), static_cast<unsigned>(p[2]));}
    static cell AMX_NATIVE_CALL ngGetPlayerMoney(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl?static_cast<cell>(pl->game.money):0;}
    static cell AMX_NATIVE_CALL ngGetPlayerWeapon(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl?static_cast<cell>(pl->game.weapon):0;}
    static cell AMX_NATIVE_CALL ngIsPlayerAlive(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl?static_cast<cell>(pl->game.alive):0;}
    static cell AMX_NATIVE_CALL ngGetPlayerAmmo(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto* pl=player(vm,p);return pl&&pl->game.weapons.contains(pl->game.weapon)?static_cast<cell>(pl->game.weapons.at(pl->game.weapon)):0;}
    static cell AMX_NATIVE_CALL ngStoreSet(AMX* vm,const cell* p){if(!argc(p,2))return 0;auto k=stringAt(vm,p[1],96),v=stringAt(vm,p[2],512);return k&&v&&self(vm)->world_.storage().set(*k,*v);}
    static cell AMX_NATIVE_CALL ngStoreGet(AMX* vm,const cell* p){if(!argc(p,3)||p[3]<1||p[3]>513)return 0;auto k=stringAt(vm,p[1],96);auto* dst=span(vm,p[2],static_cast<unsigned>(p[3]));if(!k||!dst)return 0;auto v=self(vm)->world_.storage().get(*k);if(!v||v->size()>=static_cast<unsigned>(p[3])){dst[0]=0;return 0;}for(std::size_t j=0;j<v->size();++j)dst[j]=static_cast<unsigned char>((*v)[j]);dst[v->size()]=0;return 1;}
    static cell AMX_NATIVE_CALL ngStoreDelete(AMX* vm,const cell* p){if(!argc(p,1))return 0;auto k=stringAt(vm,p[1],96);return k&&self(vm)->world_.storage().erase(*k);}
    static cell AMX_NATIVE_CALL setTimer(AMX* vm,const cell* p){
        if(!argc(p,3)||p[2]<25||p[2]>86400000||(p[3]!=0&&p[3]!=1))return 0;
        auto cb=stringAt(vm,p[1],sNAMEMAX);if(!cb||cb->empty())return 0;
        int index=-1;if(amx_FindPublic(vm,cb->c_str(),&index)!=AMX_ERR_NONE)return 0;
        auto id=self(vm)->timers_.add(*cb,static_cast<unsigned>(p[2]),p[3]!=0,Clock::now());
        if(id>static_cast<uint32_t>(std::numeric_limits<cell>::max())){self(vm)->timers_.cancel(id);return 0;}
        return static_cast<cell>(id);
    }
    static cell AMX_NATIVE_CALL killTimer(AMX* vm,const cell* p){return argc(p,1)&&p[1]>0&&self(vm)->timers_.cancel(static_cast<uint32_t>(p[1]))?1:0;}
    #include "pawn_compat.inc"
    #include "pawn_sscanf.inc"
    #include "pawn_streamer.inc"
    #include "pawn_scene.inc"
    #include "pawn_mobility.inc"
    #include "pawn_mysql.inc"
    static const AMX_NATIVE_INFO* natives(){
        static const AMX_NATIVE_INFO table[]={
            {"mysql_connect",sqlConnect},
            {"mysql_set_charset",sqlSetCharset},{"mysql_get_charset",sqlGetCharset},
            {"mysql_init_options",sqlInitOptions},
            {"mysql_set_option",sqlSetOption},
            {"mysql_close",sqlClose},
            {"mysql_errno",sqlErrno},
            {"mysql_error",sqlError},
            {"mysql_unprocessed_queries",sqlPending},
            {"mysql_escape_string",sqlEscape},
            {"mysql_format",sqlFormat},
            {"mysql_query",sqlQuery},
            {"mysql_tquery",sqlTquery},
            {"cache_get_row_count",sqlCount<0>},
            {"cache_get_field_count",sqlCount<1>},
            {"cache_get_result_count",sqlCount<2>},
            {"cache_get_field_name",sqlField},
            {"cache_set_result",sqlSetResult},
            {"cache_get_value_index",sqlGet<false,0>},
            {"cache_get_value_index_int",sqlGet<false,1>},
            {"cache_get_value_index_float",sqlGet<false,2>},
            {"cache_is_value_index_null",sqlGet<false,3>},
            {"cache_get_value_name",sqlGet<true,0>},
            {"cache_get_value_name_int",sqlGet<true,1>},
            {"cache_get_value_name_float",sqlGet<true,2>},
            {"cache_is_value_name_null",sqlGet<true,3>},
            {"cache_save",sqlSave},
            {"cache_delete",sqlDelete},
            {"cache_set_active",sqlActive},
            {"cache_unset_active",sqlUnset},
            {"cache_is_any_active",sqlAny},
            {"cache_is_valid",sqlValid},
            {"cache_affected_rows",sqlMeta<0>},
            {"cache_insert_id",sqlMeta<1>},
            {"cache_warning_count",sqlMeta<2>},
            {"cache_get_query_string",sqlQueryString},

            {"sscanf",nexusSscanf},
            {"GetPlayerVehicleSeat",mobSeat},
            {"NexusSetVehicleSeatCount",mobSeats},
            {"SetVehicleVelocity",mobSetVelocity},
            {"GetVehicleVelocity",mobGetVelocity},
            {"SetVehicleParamsEx",mobSetParams},
            {"GetVehicleParamsEx",mobGetParams},
            {"SetVehicleNumberPlate",mobSetPlate},
            {"GetVehicleNumberPlate",mobGetPlate},
            {"GetWeaponSlot",mobWeaponSlot},
            {"GetPlayerWeaponData",mobWeaponData},
            {"SetPlayerSpecialAction",mobSetAction},
            {"GetPlayerSpecialAction",mobGetAction},
            {"CreatePickup",scenePickup},
            {"DestroyPickup",sceneDestroy<DynamicKind::Pickup>},
            {"Create3DTextLabel",sceneLabel},
            {"Delete3DTextLabel",sceneDestroy<DynamicKind::Label>},
            {"Update3DTextLabelText",sceneUpdateLabel},
            {"SetPlayerCheckpoint",sceneCheckpoint},
            {"DisablePlayerCheckpoint",sceneCPAction<true>},
            {"IsPlayerInCheckpoint",sceneCPAction<false>},
            {"SetPlayerMapIcon",sceneMapIcon},
            {"RemovePlayerMapIcon",sceneRemoveMapIcon},
            {"GameTextForPlayer",sceneGameText<false>},
            {"GameTextForAll",sceneGameText<true>},
            {"CreateDynamicObject",dynObject},
            {"CreateDynamicPickup",dynPickup},
            {"CreateDynamic3DTextLabel",dynLabel},
            {"CreateDynamicCP",dynCP},
            {"GetDynamicObjectPos",dynGetVector<false>},
            {"GetDynamicObjectRot",dynGetVector<true>},
            {"SetDynamicObjectPos",dynSetVector<false>},
            {"SetDynamicObjectRot",dynSetVector<true>},
            {"UpdateDynamic3DTextLabelText",dynUpdateLabel},
            {"Streamer_IsItemVisible",dynVisible},
            {"IsPlayerInDynamicCP",dynInsideCP},
            {"NexusSetDynamicItemPosition",dynSetPositionAny},
            {"NexusGetDynamicItemPosition",dynGetPositionAny},
            {"NexusSetDynamicItemScope",dynSetScope},
            {"NexusGetDynamicItemScope",dynGetScope},
            {"NexusSetDynamicItemStreamDistance",dynSetDistance},
            {"NexusGetDynamicItemStreamDistance",dynGetDistance},
            {"NexusCountVisibleDynamicItems",dynCountVisible},
            {"IsValidDynamicObject",dynValid<DynamicKind::Object>},
            {"DestroyDynamicObject",dynDestroy<DynamicKind::Object>},
            {"IsValidDynamicPickup",dynValid<DynamicKind::Pickup>},
            {"DestroyDynamicPickup",dynDestroy<DynamicKind::Pickup>},
            {"IsValidDynamic3DTextLabel",dynValid<DynamicKind::Label>},
            {"DestroyDynamic3DTextLabel",dynDestroy<DynamicKind::Label>},
            {"IsValidDynamicCP",dynValid<DynamicKind::Checkpoint>},
            {"DestroyDynamicCP",dynDestroy<DynamicKind::Checkpoint>},

            {"EngineLog",log},{"print",log},{"GetPlayerCount",count},{"GetMaxPlayers",maxPlayers},
            {"IsPlayerConnected",connected},{"GetPlayerName",name},{"GetPlayerPos",getPos},
            {"SetPlayerPos",setPos},{"SetTimer",setTimer},{"KillTimer",killTimer},
            {"CreateVehicle",createVehicle},{"AddStaticVehicle",createVehicle},{"AddStaticVehicleEx",createVehicle},{"DestroyVehicle",destroyVehicle},{"IsValidVehicle",validVehicle},{"GetVehiclePos",getEntityPos<vehicle>},{"SetVehiclePos",setEntityPos<&World::setVehiclePosition>},
            {"CreateObject",createObject},{"DestroyObject",destroyObject},{"IsValidObject",validObject},{"GetObjectPos",getEntityPos<object>},{"SetObjectPos",setEntityPos<&World::setObjectPosition>},
            {"SetPlayerVirtualWorld",setDimension<&World::setPlayerWorld>},{"SetPlayerInterior",setDimension<&World::setPlayerInterior>},
            {"GetPlayerVirtualWorld",getDimension<player,false>},{"GetPlayerInterior",getDimension<player,true>},
            {"SetVehicleVirtualWorld",setDimension<&World::setVehicleWorld>},{"LinkVehicleToInterior",setDimension<&World::setVehicleInterior>},
            {"GetVehicleVirtualWorld",getDimension<vehicle,false>},{"GetVehicleInterior",getDimension<vehicle,true>},
            {"SetObjectVirtualWorld",setDimension<&World::setObjectWorld>},{"SetObjectInterior",setDimension<&World::setObjectInterior>},
            {"GetObjectVirtualWorld",getDimension<object,false>},{"GetObjectInterior",getDimension<object,true>},
            {"GetPlayerVehicleID",playerVehicle},{"GetVehicleDriver",driver},{"PutPlayerInVehicle",putInVehicle},{"RemovePlayerFromVehicle",removeFromVehicle},
            {"SetPlayerHealth",ngSetPlayerHealth},
            {"GetPlayerHealth",ngGetPlayerHealth},
            {"SetPlayerArmour",ngSetPlayerArmour},
            {"GetPlayerArmour",ngGetPlayerArmour},
            {"SetPlayerFacingAngle",ngSetPlayerFacingAngle},
            {"GetPlayerFacingAngle",ngGetPlayerFacingAngle},
            {"SetPlayerSkin",ngSetPlayerSkin},
            {"GetPlayerSkin",ngGetPlayerSkin},
            {"SetPlayerColor",ngSetPlayerColor},
            {"GetPlayerColor",ngGetPlayerColor},
            {"SetPlayerScore",ngSetPlayerScore},
            {"GetPlayerScore",ngGetPlayerScore},
            {"GivePlayerMoney",ngGivePlayerMoney},
            {"ResetPlayerMoney",ngResetPlayerMoney},
            {"TogglePlayerControllable",ngTogglePlayerControllable},
            {"SpawnPlayer",ngSpawnPlayer},
            {"GivePlayerWeapon",ngGivePlayerWeapon},
            {"SetPlayerArmedWeapon",ngSetPlayerArmedWeapon},
            {"ResetPlayerWeapons",ngResetPlayerWeapons},
            {"EngineDamagePlayer",ngEngineDamagePlayer},
            {"EngineSetSpawn",ngEngineSetSpawn},
            {"EngineMessage",ngEngineMessage},
            {"EngineShowDialog",ngEngineShowDialog},
            {"EngineSetHUD",ngEngineSetHUD},
            {"EngineRemoveHUD",ngEngineRemoveHUD},
            {"GetPlayerMoney",ngGetPlayerMoney},
            {"GetPlayerWeapon",ngGetPlayerWeapon},
            {"IsPlayerAlive",ngIsPlayerAlive},
            {"GetPlayerAmmo",ngGetPlayerAmmo},
            {"StoreSet",ngStoreSet},
            {"StoreGet",ngStoreGet},
            {"StoreDelete",ngStoreDelete},
            {"format",compatFormat},
            {"printf",compatPrintf},
            {"strlen",compatStrlen},
            {"strcmp",compatStrcmp},
            {"strcat",compatStrcat},
            {"strfind",compatStrfind},
            {"strmid",compatStrmid},
            {"strval",compatStrval},
            {"valstr",compatValstr},
            {"SetTimerEx",compatTimerEx},
            {"GetTickCount",compatTickCount},
            {"gettime",compatTime},
            {"getdate",compatDate},
            {"GetPlayerState",compatPlayerState},
            {"IsPlayerInVehicle",compatInVehicle},
            {"IsPlayerInAnyVehicle",compatAnyVehicle},
            {"IsPlayerNPC",compatIsNpc},
            {"IsPlayerInRangeOfPoint",compatRange},
            {"GetPlayerDistanceFromPoint",compatDistance},
            {"GetPlayerPing",compatPing},
            {"GetVehicleModel",compatVehicleModel},
            {"GetVehicleZAngle",compatVehicleAngle},
            {"SetVehicleZAngle",compatSetVehicleAngle},
            {"SendClientMessage",compatMessage},
            {"SendClientMessageToAll",compatMessageAll},
            {"ShowPlayerDialog",compatShowDialog},
            {"GetPlayerDialogID",compatDialogId},
            {"CreatePlayerTextDraw",compatCreatePTD},
            {"PlayerTextDrawDestroy",compatDestroyPTD},
            {"PlayerTextDrawShow",compatShowPTD<true>},
            {"PlayerTextDrawHide",compatShowPTD<false>},
            {"PlayerTextDrawSetString",compatSetPTDString},
            {"PlayerTextDrawColor",compatPTDUint<&PlayerTextDraw::color,0xffffffffu>},
            {"PlayerTextDrawBoxColor",compatPTDUint<&PlayerTextDraw::boxColor,0xffffffffu>},
            {"PlayerTextDrawBackgroundColor",compatPTDUint<&PlayerTextDraw::background,0xffffffffu>},
            {"PlayerTextDrawFont",compatPTDUint<&PlayerTextDraw::font,5>},
            {"PlayerTextDrawAlignment",compatPTDUint<&PlayerTextDraw::align,3>},
            {"PlayerTextDrawSetOutline",compatPTDUint<&PlayerTextDraw::outline,10>},
            {"PlayerTextDrawSetShadow",compatPTDUint<&PlayerTextDraw::shadow,10>},
            {"PlayerTextDrawUseBox",compatPTDBool<&PlayerTextDraw::box>},
            {"PlayerTextDrawSetProportional",compatPTDBool<&PlayerTextDraw::proportional>},
            {"PlayerTextDrawSetSelectable",compatPTDBool<&PlayerTextDraw::selectable>},
            {"PlayerTextDrawLetterSize",compatPTDPair<&PlayerTextDraw::letterX,&PlayerTextDraw::letterY>},
            {"PlayerTextDrawTextSize",compatPTDPair<&PlayerTextDraw::textX,&PlayerTextDraw::textY>},
            {"SetVehicleToRespawn",compatRespawnVehicle},{"GetVehicleHealth",compatVehicleHealth},{"SetVehicleHealth",compatSetVehicleHealth},{"ChangeVehicleColor",compatVehicleColor},
            {nullptr,nullptr}
        };
        return table;
    }
    static int AMXAPI callback(AMX* vm,cell index,cell* result,const cell* params){
        auto* a=self(vm);
        if(!a||index<0||static_cast<std::size_t>(index)>=a->dispatch_.size()||!result||!params||
           params[0]<0||params[0]%sizeof(cell)||params[0]>1024)return AMX_ERR_NATIVE;
        // Params sit in the active stack. Validate the declared span before calling a native.
        if(params[0]+static_cast<cell>(sizeof(cell))>vm->stp-vm->stk)return AMX_ERR_MEMACCESS;
        try{vm->error=AMX_ERR_NONE;*result=a->dispatch_[static_cast<std::size_t>(index)](vm,params);return vm->error;}
        catch(...){return AMX_ERR_NATIVE;}
    }
    void disable(const char* where,int error){
        running_=false;timers_.clear();
        std::cerr<<"[pawn] "<<where<<": AMX error "<<error;
        if(!remaining_)std::cerr<<" (instruction budget exceeded)";
        std::cerr<<"\n[pawn] Gamemode disabled after callback failure\n";
    }
    bool exec(int index,const char* label,std::span<const Arg> args={},cell* returned=nullptr){
        if(!running_)return false;
        // Push in reverse Pawn calling order; reclaim all temporary string storage after call.
        const auto heap=vm_.hea,stack=vm_.stk;
        const auto originalParam=vm_.paramcount;
        remaining_=Budget;
        int status=AMX_ERR_NONE;
        for(auto it=args.end();it!=args.begin();){
            --it;
            if(auto* number=std::get_if<cell>(&*it))status=amx_Push(&vm_,*number);
            else{
                auto str=std::get<std::string_view>(*it);
                std::string copy(str);cell address=0;
                status=amx_PushString(&vm_,&address,nullptr,copy.c_str(),0,0);
            }
            if(status!=AMX_ERR_NONE)break;
        }
        cell result=0;
        if(status==AMX_ERR_NONE)status=amx_Exec(&vm_,&result,index);
        vm_.hea=heap;vm_.stk=stack;vm_.paramcount=originalParam;
        if(status!=AMX_ERR_NONE){disable(label,status);return false;}
        if(returned)*returned=result;
        return true;
    }
    bool publicCall(const char* function,std::initializer_list<Arg> args={}){
        if(!running_)return false;
        int index=0;
        if(amx_FindPublic(&vm_,function,&index)!=AMX_ERR_NONE)return true;
        return exec(index,function,{args.begin(),args.size()});
    }
public:
    PawnRuntime(World& world,TimerManager& timers,bool sql,const std::string& library):world_(world),timers_(timers){if(sql&&!mysql_.open(library))throw std::runtime_error("MySQL enabled but MariaDB Connector/C unavailable");}
    ~PawnRuntime()override{stop();}
    const char* name()const override{return "Pawn/AMX 3.10.11";}
    bool running()const override{return running_;}
    void start(const std::string& file)override{
        if(initialized_)throw std::runtime_error("Pawn runtime already initialized");
        image_=loadImage(file);
        int status=amx_Init(&vm_,image_.data());
        if(status!=AMX_ERR_NONE)throw std::runtime_error("AMX initialization error "+std::to_string(status));
        initialized_=true;
        if(amx_SetUserData(&vm_,RuntimeTag,this)!=AMX_ERR_NONE||amx_SetUserData(&vm_,BudgetTag,&remaining_)!=AMX_ERR_NONE)
            throw std::runtime_error("AMX userdata error");
        amx_SetCallback(&vm_,callback);
        // Resolve every imported native before registration overwrites the name offsets
        // with wide host pointers. Unknown natives fail explicitly.
        int total=0;
        amx_NumNatives(&vm_,&total);
        std::vector<AMX_NATIVE_INFO> all;
        for(auto* table:{natives(),core_Natives,float_Natives})for(auto* entry=table;entry->name;++entry)all.push_back(*entry);
        all.push_back({nullptr,nullptr});
        for(int i=0;i<total;++i){
            char n[sNAMEMAX+1]{};
            if(amx_GetNative(&vm_,i,n)!=AMX_ERR_NONE)throw std::runtime_error("Cannot resolve AMX native");
            auto found=std::find_if(all.begin(),all.end(),[&](auto item){return item.name&&std::strcmp(item.name,n)==0;});
            if(found==all.end())throw std::runtime_error(std::string("Unsupported Pawn native: ")+n);
            dispatch_.push_back(found->func);
        }
        status=amx_Register(&vm_,all.data(),-1);
        if(status!=AMX_ERR_NONE)throw std::runtime_error("AMX native registration error "+std::to_string(status));
        running_=true;
        const auto header=read<AMX_HEADER>(image_,0);
        if((header.cip>=0&&!exec(AMX_EXEC_MAIN,"main"))||!publicCall("OnGameModeInit")){
            stop();throw std::runtime_error("Pawn gamemode initialization failed: "+file);
        }
        std::cout<<"[script] Pawn/AMX gamemode loaded: "<<file<<'\n';
    }
    bool requestSpawn(unsigned playerId)override{
        if(!running_)return false;
        int index=0;
        if(amx_FindPublic(&vm_,"OnPlayerRequestSpawn",&index)!=AMX_ERR_NONE)return true;
        const std::array<Arg,1> args{static_cast<cell>(playerId)};
        cell decision=0;
        return exec(index,"OnPlayerRequestSpawn",args,&decision)&&decision!=0;
    }
    bool legacyChat(const PlayerEvent& e)override{
        const bool command=e.type==EventType::Command;
        if(!running_)return false;
        const char* callback=command?"OnPlayerCommandText":"OnPlayerText";
        int index=0;
        if(amx_FindPublic(&vm_,callback,&index)!=AMX_ERR_NONE)return !command;
        const std::array<Arg,2> args{static_cast<cell>(e.playerId),std::string_view(e.detail)};
        cell decision=0;
        return exec(index,callback,args,&decision)&&decision!=0;
    }
    void event(const PlayerEvent& e)override{
        cell id=static_cast<cell>(e.playerId);
        switch(e.type){
            case EventType::EnterDynamicCP:publicCall("OnPlayerEnterDynamicCP",{id,static_cast<cell>(e.entityId)});break;
            case EventType::LeaveDynamicCP:publicCall("OnPlayerLeaveDynamicCP",{id,static_cast<cell>(e.entityId)});break;
            case EventType::StaticPickup:publicCall("OnPlayerPickUpPickup",{id,static_cast<cell>(e.entityId)});break;
            case EventType::EnterCheckpoint:publicCall("OnPlayerEnterCheckpoint",{id});break;
            case EventType::LeaveCheckpoint:publicCall("OnPlayerLeaveCheckpoint",{id});break;
            case EventType::DynamicPickup:publicCall("OnPlayerPickUpDynamicPickup",{id,static_cast<cell>(e.entityId)});break;
            case EventType::Connect:publicCall("OnPlayerConnect",{id});break;
            case EventType::Disconnect:{
                cell reason=e.detail=="timeout"?0:e.detail=="quit"?1:3;
                publicCall("OnPlayerDisconnect",{id,reason});break;
            }
            case EventType::Position:
                publicCall("OnPlayerPosition",{id,std::bit_cast<cell>(e.position.x),std::bit_cast<cell>(e.position.y),std::bit_cast<cell>(e.position.z)});break;
            case EventType::Spawn:publicCall("OnPlayerSpawn",{id});break;
            case EventType::Save:publicCall("OnPlayerSave",{id});break;
            case EventType::Death:publicCall("OnPlayerDeath",{id,static_cast<cell>(e.entityId),static_cast<cell>(e.response)});break;
            case EventType::Damage:publicCall("OnPlayerDamage",{id,static_cast<cell>(e.entityId),std::bit_cast<cell>(e.amount)});break;
            case EventType::Command:publicCall("OnPlayerCommandText",{id,std::string_view(e.detail)});break;
            case EventType::LegacyDialogResponse:publicCall("OnDialogResponse",{id,static_cast<cell>(e.entityId),static_cast<cell>(e.response),static_cast<cell>(e.listitem),std::string_view(e.detail)});break;
            case EventType::DialogResponse:publicCall("OnEngineDialogResponse",{id,static_cast<cell>(e.entityId),static_cast<cell>(e.response),std::string_view(e.detail)});break;
            case EventType::Text:publicCall("OnPlayerText",{id,std::string_view(e.detail)});break;
            case EventType::EnterVehicle:publicCall("OnPlayerEnterVehicle",{id,static_cast<cell>(e.entityId),static_cast<cell>(e.response)});break;
            case EventType::ExitVehicle:publicCall("OnPlayerExitVehicle",{id,static_cast<cell>(e.entityId)});break;
        }
    }
    void timer(const TimerFired& t)override{
        if(!running_)return;
        int index=0;if(amx_FindPublic(&vm_,t.callback.c_str(),&index)!=AMX_ERR_NONE)return;
        std::vector<Arg> args;args.reserve(t.args.size());
        for(const auto& a:t.args){if(auto v=std::get_if<std::int32_t>(&a))args.emplace_back(static_cast<cell>(*v));else args.emplace_back(std::string_view(std::get<std::string>(a)));}
        exec(index,t.callback.c_str(),args);
    }
    void poll()override{
        if(!running_)return;
        for(unsigned i=0;i<8&&running_;++i){
            auto done=mysql_.poll();if(!done)break;
            auto previous=sqlActive_;
            if(done->result.error){
                sqlActive_.reset();
                publicCall("OnQueryError",{static_cast<cell>(done->result.error),std::string_view(done->result.message),std::string_view(done->callback),std::string_view(done->result.query),static_cast<cell>(done->handle)});
            }else if(!done->callback.empty()){
                sqlActive_=std::make_shared<SqlResult>(std::move(done->result));
                int index=0;if(amx_FindPublic(&vm_,done->callback.c_str(),&index)==AMX_ERR_NONE){
                    std::vector<Arg> args;for(const auto& a:done->args){if(auto v=std::get_if<std::int32_t>(&a))args.emplace_back(static_cast<cell>(*v));else args.emplace_back(std::string_view(std::get<std::string>(a)));}
                    exec(index,done->callback.c_str(),args);
                }
            }
            sqlActive_=std::move(previous);
        }
    }
    void stop()override{
        if(!initialized_)return;
        if(running_)publicCall("OnGameModeExit");
        running_=false;timers_.clear();mysql_.stop();sqlActive_.reset();sqlCaches_.clear();sqlOptions_.clear();
        amx_Cleanup(&vm_);initialized_=false;vm_={};dispatch_.clear();image_.clear();
    }
};
}
std::unique_ptr<ScriptRuntime> makePawnRuntime(World& world,TimerManager& timers,bool sql,const std::string& library){
    return std::make_unique<PawnRuntime>(world,timers,sql,library);
}
}
