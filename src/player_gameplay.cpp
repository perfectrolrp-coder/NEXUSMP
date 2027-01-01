#include "engine/world.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <locale>
#include <iomanip>
#include <limits>
namespace engine {
bool World::setHealth(unsigned id,float v){
    auto* p=getById(id);if(!p||!std::isfinite(v)||v<0||v>100)return false;
    if(!p->game.alive&&v>0)return false; // respawn explicitly
    p->game.health=v;if(v==0){p->game.alive=false;exitVehicle(id,false);}return true;
}
bool World::setArmour(unsigned id,float v){auto* p=getById(id);if(!p||!std::isfinite(v)||v<0||v>100)return false;p->game.armour=v;return true;}
bool World::setAngle(unsigned id,float v){auto* p=getById(id);if(!p||!std::isfinite(v)||v<0||v>=360)return false;p->game.angle=v;return true;}
bool World::setSkin(unsigned id,unsigned v){auto* p=getById(id);if(!p||v>65535)return false;p->game.skin=v;return true;}
bool World::setColor(unsigned id,unsigned v){auto* p=getById(id);if(!p)return false;p->game.color=v;return true;}
bool World::setScore(unsigned id,int v){auto* p=getById(id);if(!p||v<0||v>1000000000)return false;p->game.score=static_cast<unsigned>(v);return true;}
bool World::giveMoney(unsigned id,int v){
    auto* p=getById(id);if(!p)return false;
    auto sum=static_cast<long long>(p->game.money)+v;if(sum<-1000000000||sum>1000000000)return false;
    p->game.money=static_cast<int>(sum);return true;
}
bool World::resetMoney(unsigned id){auto* p=getById(id);if(!p)return false;p->game.money=0;return true;}
bool World::setControllable(unsigned id,bool v){auto* p=getById(id);if(!p)return false;p->game.controllable=v;if(!v)p->motion={};return true;}
bool World::setSpawn(unsigned id,unsigned skin,Position pos,float angle){
    auto* p=getById(id);if(!p||skin>65535||!validPosition(pos)||!std::isfinite(angle)||angle<0||angle>=360)return false;
    p->game.spawn=pos;p->game.spawnSkin=skin;p->game.spawnAngle=angle;return true;
}
bool World::spawn(unsigned id,bool notify){
    auto* p=getById(id);if(!p||(notify&&(p->game.alive||!p->game.controllable)))return false;
    exitVehicle(id,false);auto& g=p->game;g.health=100;g.armour=0;g.alive=true;g.controllable=true;g.skin=g.spawnSkin;g.angle=g.spawnAngle;g.weapon=0;g.specialAction=0;g.weapons.clear();p->position=g.spawn;p->motion={};
    if(notify)emit({EventType::Spawn,id,p->name,p->position,{}});
    return true;
}
bool World::approveLegacySpawn(unsigned id,std::uint64_t generation){
    auto* p=getById(id);
    if(!p||p->generation!=generation||!p->token.empty())return false;
    return !spawnRequestListener_||spawnRequestListener_(id);
}
bool World::completeLegacySpawn(unsigned id,std::uint64_t generation){
    auto* p=getById(id);
    if(!p||p->generation!=generation||!p->token.empty()||!spawn(id,false))return false;
    p->legacySpawned=true;
    emit({EventType::Spawn,id,p->name,p->position,{}});
    return true;
}
int weaponSlot(unsigned w){
    if(w<=1)return 0;
    if(w<=9)return 1;
    if(w<=15)return 10;
    if(w<=18||w==39)return 8;
    if(w>=22&&w<=24)return 2;
    if(w>=25&&w<=27)return 3;
    if(w==28||w==29||w==32)return 4;
    if(w==30||w==31)return 5;
    if(w==33||w==34)return 6;
    if(w>=35&&w<=38)return 7;
    if(w==40)return 12;
    if(w>=41&&w<=43)return 9;
    if(w>=44&&w<=46)return 11;
    return -1;
}
bool World::giveWeapon(unsigned id,unsigned w,unsigned ammo){
    auto* p=getById(id);int slot=weaponSlot(w);
    if(!p||!p->game.alive||w==0||slot<0||ammo<1||ammo>99999)return false;
    auto& g=p->game;auto it=g.weapons.find(w);
    unsigned old=it==g.weapons.end()?0:it->second;if(old+ammo>99999)return false;
    bool replaceArmed=false;
    for(auto other=g.weapons.begin();other!=g.weapons.end();){
        if(other->first!=w&&weaponSlot(other->first)==slot){
            replaceArmed|=g.weapon==other->first;other=g.weapons.erase(other);
        }else ++other;
    }
    g.weapons[w]=old+ammo;if(!g.weapon||replaceArmed)g.weapon=w;return true;
}
bool World::getWeaponData(unsigned id,unsigned slot,unsigned& weapon,unsigned& ammo){
    auto* p=getById(id);if(!p||slot>12)return false;
    weapon=ammo=0;
    for(auto [w,a]:p->game.weapons)if(weaponSlot(w)==static_cast<int>(slot)){weapon=w;ammo=a;break;}
    return true;
}
bool World::setSpecialAction(unsigned id,unsigned action){
    auto* p=getById(id);
    // Only action codes representable by the server's metadata model.
    if(!p||!p->game.alive||!((action<=13)||(action>=20&&action<=25)||action==68))return false;
    p->game.specialAction=action;return true;
}
bool World::selectWeapon(unsigned id,unsigned w){auto* p=getById(id);if(!p||!p->game.alive||(w&&!p->game.weapons.contains(w)))return false;p->game.weapon=w;return true;}
bool World::resetWeapons(unsigned id){auto* p=getById(id);if(!p)return false;p->game.weapons.clear();p->game.weapon=0;return true;}
bool World::damage(unsigned victim,unsigned attacker,float amount,bool notify){
    auto* p=getById(victim);if(!p||!p->game.alive||!std::isfinite(amount)||amount<=0||amount>200)return false;
    if(attacker!=256&&!getById(attacker))return false;
    auto& g=p->game;auto absorb=std::min(g.armour,amount);g.armour-=absorb;g.health=std::max(0.0f,g.health-(amount-absorb));
    const bool dead=g.health==0;if(dead){g.alive=false;exitVehicle(victim,false);}
    if(notify){emit({EventType::Damage,victim,p->name,p->position,{},attacker,amount});if(dead)emit({EventType::Death,victim,p->name,p->position,{},attacker});}
    return true;
}
bool World::attack(unsigned attacker,unsigned victim,Clock::time_point now){
    auto* a=getById(attacker);auto* b=getById(victim);
    if(!a||!b||a==b||!a->game.alive||!b->game.alive||!a->game.controllable||a->dimension!=b->dimension)return false;
    auto& g=a->game;unsigned w=g.weapon;
    if(!w||!g.weapons.contains(w)||!g.weapons.at(w)||distanceSquared(a->position,b->position)>900.0f||now-g.shot<std::chrono::milliseconds(500))return false;
    --g.weapons[w];g.shot=now;return damage(victim,attacker,25,true);
}
bool World::legacyChat(unsigned id,std::uint64_t generation,const std::string& text,bool isCommand){
    auto* p=getById(id);
    if(!p||p->generation!=generation||!p->token.empty()||!p->legacySpawned||!validText(text,120)||
       (isCommand&&text.front()!='/'))return false;
    if(isCommand&&roleplayCommand(id,text))return true;
    if(!legacyChatListener_)return !isCommand;
    return legacyChatListener_({isCommand?EventType::Command:EventType::Text,id,p->name,p->position,text});
}
bool World::command(unsigned id,const std::string& cmd){auto* p=getById(id);if(!p||!validText(cmd,120)||cmd.front()!='/')return false;if(roleplayCommand(id,cmd))return true;emit({EventType::Command,id,p->name,p->position,cmd});return true;}
bool World::message(unsigned id,const std::string& text,std::optional<unsigned> color){
    auto* p=getById(id);if(!p||!validText(text,200))return false;auto& g=p->game;if(g.messageSerial==std::numeric_limits<unsigned>::max())return false;
    if(g.messages.size()>=32)g.messages.pop_front();
    g.messages.push_back({++g.messageSerial,text,color});return true;
}
bool World::showDialog(unsigned id,unsigned d,const std::string& title,const std::string& body){
    auto* p=getById(id);if(!p||d>65535||!validText(title,64)||!validText(body,320,true)||p->game.dialogSerial==std::numeric_limits<unsigned>::max())return false;
    p->game.legacyDialog.reset();
    p->game.dialog=Dialog{d,++p->game.dialogSerial,title,body};return true;
}
bool World::dialogResponse(unsigned id,unsigned serial,unsigned response,const std::string& text){
    auto* p=getById(id);if(!p||!p->game.dialog||p->game.dialog->serial!=serial||response>1||!validText(text,120,true))return false;
    unsigned d=p->game.dialog->id;p->game.dialog.reset();emit({EventType::DialogResponse,id,p->name,p->position,text,d,0,response});return true;
}
bool World::setHud(unsigned id,unsigned item,float x,float y,const std::string& text){
    auto* p=getById(id);if(!p||item>65535||!std::isfinite(x)||!std::isfinite(y)||x<0||x>1||y<0||y>1||!validText(text,120))return false;
    auto& hud=p->game.hud;if(!hud.contains(item)&&hud.size()>=32)return false;hud[item]={x,y,text};return true;
}
bool World::removeHud(unsigned id,unsigned item){auto* p=getById(id);return p&&p->game.hud.erase(item)!=0;}
std::string World::profile(unsigned id){
    auto* p=getById(id);if(!p)return "ME1 ERR SESSION";auto& g=p->game;
    std::ostringstream s;s.imbue(std::locale::classic());s<<"ME1 PROFILE "<<g.health<<' '<<g.armour<<' '<<g.skin<<' '<<g.angle<<' '<<g.money<<' '<<g.score<<' '<<g.color<<' '<<g.alive<<' '<<g.controllable<<' '<<g.weapon;return s.str();
}
std::string World::visibleProfile(unsigned viewer,unsigned id){
    auto* a=getById(viewer);auto* p=getById(id);
    if(!a||!p||a->dimension!=p->dimension||distanceSquared(a->position,p->position)>static_cast<float>(streamDistance_*streamDistance_))return "ME1 ERR NOT_VISIBLE";
    const auto& g=p->game;
    std::ostringstream s;s.imbue(std::locale::classic());s<<"ME1 DETAIL "<<id<<' '<<g.health<<' '<<g.armour<<' '<<g.skin<<' '<<g.angle<<' '<<g.color<<' '<<g.alive<<' '<<g.weapon;return s.str();
}
std::string World::loadout(unsigned id){
    auto* p=getById(id);if(!p)return "ME1 ERR SESSION";std::ostringstream s;s<<"ME1 LOADOUT "<<p->game.weapons.size();for(auto [w,a]:p->game.weapons)s<<' '<<w<<':'<<a;return s.str();
}
std::string World::ui(unsigned id,unsigned cursor,unsigned after){
    auto* p=getById(id);if(!p)return "ME1 ERR SESSION";
    auto& g=p->game;std::string body;unsigned next=0,latest=after;
    // Separate pages for HUD (cursor), messages (monotonic sequence), dialog.
    if(cursor==0&&g.dialog){auto& d=*g.dialog;body="\nD "+std::to_string(d.id)+" "+std::to_string(d.serial)+" "+hexText(d.title)+" "+hexText(d.body);}
    else if(cursor==0)body="\nD -";
    // HUD is one item per page to keep datagrams bounded.
    auto it=g.hud.lower_bound(cursor?cursor-1:0);if(it!=g.hud.end()){
        std::ostringstream s;s.imbue(std::locale::classic());s<<"\nH "<<it->first<<' '<<it->second.x<<' '<<it->second.y<<' '<<hexText(it->second.text);
        if(body.size()+s.str().size()<=1050){body+=s.str();++it;if(it!=g.hud.end())next=it->first+1;}else next=it->first+1;
    }
    for(auto& [seq,msg,color]:g.messages){if(seq<=after)continue;auto row="\nM "+std::to_string(seq)+" "+hexText(msg);if(color)row+=" "+std::to_string(*color);if(body.size()+row.size()>1050)break;body+=row;latest=seq;}
    return "ME1 UI "+std::to_string(next)+" "+std::to_string(latest)+body;
}
}
