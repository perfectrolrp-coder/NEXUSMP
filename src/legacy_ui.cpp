#include "engine/world.hpp"
#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <limits>
namespace engine {
static bool validMultiline(const std::string& s,std::size_t limit){
    return s.size()<=limit&&std::none_of(s.begin(),s.end(),[](unsigned char c){return (c<32&&c!='\n'&&c!='\r'&&c!='\t')||c==127;});
}
bool World::showLegacyDialog(unsigned id,int d,unsigned style,const std::string& title,const std::string& body,const std::string& b1,const std::string& b2){
    auto* p=getById(id);if(!p)return false;
    if(d==-1){p->game.dialog.reset();p->game.legacyDialog.reset();return true;}
    if(d<0||d>32767||style>5||!validText(title,64,true)||!validMultiline(body,4096)||!validText(b1,32,true)||!validText(b2,32,true)||p->game.dialogSerial==std::numeric_limits<unsigned>::max())return false;
    p->game.dialog.reset();p->game.legacyDialog=LegacyDialog{static_cast<unsigned>(d),++p->game.dialogSerial,style,title,body,b1,b2};return true;
}
std::string World::legacyDialogPage(unsigned id,unsigned offset){
    auto* p=getById(id);if(!p||!p->game.legacyDialog)return "ME1 LDIALOG -";
    auto& d=*p->game.legacyDialog;
    if(offset>d.body.size())return "ME1 ERR BAD_CURSOR";
    auto part=d.body.substr(offset,350);auto next=offset+part.size();
    return "ME1 LDIALOG "+std::to_string(d.id)+" "+std::to_string(d.serial)+" "+std::to_string(d.style)+" "+std::to_string(next<d.body.size()?next:0)+" "+hexText(d.title)+" "+hexText(d.button1)+" "+hexText(d.button2)+" "+hexText(part);
}
bool World::legacyDialogResponse(unsigned id,unsigned serial,unsigned response,int listitem,const std::string& text){
    auto* p=getById(id);if(!p||!p->game.legacyDialog||p->game.legacyDialog->serial!=serial||response>1||!validText(text,120,true))return false;
    auto d=*p->game.legacyDialog;
    const bool list=d.style==2||d.style==4||d.style==5;
    int rows=d.body.empty()?0:static_cast<int>(std::count(d.body.begin(),d.body.end(),'\n'))+(d.body.back()!='\n');
    if(d.style==5)rows=std::max(0,rows-1);
    if(response==1&&list){if(listitem<0||listitem>=rows)return false;}
    else if(listitem!=-1)return false;
    p->game.legacyDialog.reset();
    emit({EventType::LegacyDialogResponse,id,p->name,p->position,text,d.id,0,response,listitem});
    return true;
}
unsigned World::createTextdraw(unsigned id,float x,float y,const std::string& text){
    auto* p=getById(id);
    if(!p||!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>4096||std::abs(y)>4096||!validText(text,255,true)||p->game.textdraws.size()>=256)return 65535;
    unsigned slot=0;while(p->game.textdraws.contains(slot))++slot;
    PlayerTextDraw t;t.x=x;t.y=y;t.text=text;p->game.textdraws.emplace(slot,std::move(t));return slot;
}
std::string World::textdrawPage(unsigned id,unsigned cursor){
    auto* p=getById(id);if(!p)return "ME1 ERR SESSION";
    auto& map=p->game.textdraws;
    auto it=map.lower_bound(cursor?cursor-1:0);while(it!=map.end()&&!it->second.shown)++it;
    if(it==map.end())return "ME1 PTD 0 -";
    auto& t=it->second;auto slot=it->first;++it;while(it!=map.end()&&!it->second.shown)++it;
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<"ME1 PTD "<<(it==map.end()?0:it->first+1)<<' '<<slot<<' '<<t.x<<' '<<t.y<<' '<<t.letterX<<' '<<t.letterY<<' '<<t.textX<<' '<<t.textY<<' '<<t.color<<' '<<t.boxColor<<' '<<t.background<<' '<<t.font<<' '<<t.align<<' '<<t.outline<<' '<<t.shadow<<' '<<t.box<<' '<<t.proportional<<' '<<t.selectable<<' '<<hexText(t.text);
    return s.str();
}
}
namespace engine {
bool World::setCheckpoint(unsigned id,Position position,float radius){
    auto* p=getById(id);
    if(!p||!validPosition(position)||!std::isfinite(radius)||radius<=0||radius>500)return false;
    p->game.checkpoint=Checkpoint{position,radius,false};return true;
}
bool World::disableCheckpoint(unsigned id){
    auto* p=getById(id);if(!p)return false;p->game.checkpoint.reset();return true;
}
bool World::insideCheckpoint(unsigned id){
    auto* p=getById(id);return p&&p->game.alive&&p->game.checkpoint&&distanceSquared(p->position,p->game.checkpoint->position)<=p->game.checkpoint->radius*p->game.checkpoint->radius;
}
void World::tickLegacyCheckpoints(){
    std::vector<unsigned> ids;for(auto& entry:players_)ids.push_back(entry.second.id);
    for(auto id:ids){
        auto* p=getById(id);if(!p||!p->game.checkpoint)continue;
        bool inside=insideCheckpoint(id);if(inside==p->game.checkpoint->inside)continue;
        p->game.checkpoint->inside=inside;
        emit({inside?EventType::EnterCheckpoint:EventType::LeaveCheckpoint,id,p->name,p->position,""});
    }
}
bool World::setMapIcon(unsigned id,unsigned slot,MapIcon icon){
    auto* p=getById(id);if(!p||slot>=100||icon.type>63||icon.style>3||!validPosition(icon.position))return false;
    p->game.mapIcons.insert_or_assign(slot,icon);return true;
}
bool World::removeMapIcon(unsigned id,unsigned slot){
    auto* p=getById(id);return p&&slot<100&&p->game.mapIcons.erase(slot)>0;
}
static bool validGameText(const std::string& text,unsigned duration,unsigned style){
    return validText(text,144)&&duration>=1&&duration<=60000&&style<=6;
}
bool World::gameText(unsigned id,const std::string& text,unsigned duration,unsigned style){
    auto* p=getById(id);if(!p||!validGameText(text,duration,style)||p->game.gameTextSerial==std::numeric_limits<unsigned>::max())return false;
    p->game.gameText=GameText{++p->game.gameTextSerial,style,Clock::now()+std::chrono::milliseconds(duration),text};return true;
}
bool World::gameTextAll(const std::string& text,unsigned duration,unsigned style){
    if(!validGameText(text,duration,style))return false;
    bool ok=true;for(auto& entry:players_)if(!gameText(entry.second.id,text,duration,style))ok=false;
    return ok;
}
std::string World::checkpointPage(unsigned id){
    auto* p=getById(id);if(!p||!p->game.checkpoint)return "ME1 CHECKPOINT -";
    const auto& c=*p->game.checkpoint;std::ostringstream s;s.imbue(std::locale::classic());
    s<<"ME1 CHECKPOINT "<<c.position.x<<' '<<c.position.y<<' '<<c.position.z<<' '<<c.radius;return s.str();
}
std::string World::mapIconPage(unsigned id,unsigned cursor){
    auto* p=getById(id);if(!p)return "ME1 ERR SESSION";
    auto& m=p->game.mapIcons;auto it=m.lower_bound(cursor?cursor-1:0);
    if(it==m.end())return "ME1 MAPICON 0 -";
    auto slot=it->first;const auto& i=it->second;++it;
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<"ME1 MAPICON "<<(it==m.end()?0:it->first+1)<<' '<<slot<<' '<<i.position.x<<' '<<i.position.y<<' '<<i.position.z<<' '<<i.type<<' '<<i.color<<' '<<i.style;return s.str();
}
std::string World::gameTextPage(unsigned id,Clock::time_point now){
    // Packet batches share an older tick timestamp; text can be created in that batch.
    now=std::max(now,Clock::now());
    auto* p=getById(id);if(!p||!p->game.gameText)return "ME1 GTEXT -";
    const auto& t=*p->game.gameText;
    if(now>=t.expires){p->game.gameText.reset();return "ME1 GTEXT -";}
    return "ME1 GTEXT "+std::to_string(t.serial)+" "+std::to_string(std::chrono::ceil<std::chrono::milliseconds>(t.expires-now).count())+" "+std::to_string(t.style)+" "+hexText(t.text);
}
}
