#pragma once
#include "engine/events.hpp"
#include "engine/timers.hpp"
#include <map>
#include <deque>
#include <optional>
#include <string>
#include <cstdint>
namespace engine {
struct Dialog {unsigned id=0, serial=0; std::string title,body;};
struct HudItem {float x=0,y=0;std::string text;};
struct LegacyDialog {unsigned id=0,serial=0,style=0;std::string title,body,button1,button2;};
struct PlayerTextDraw {
    float x=0,y=0,letterX=0.5f,letterY=1.0f,textX=0,textY=0;
    std::string text;unsigned color=0xffffffff,boxColor=0x000000ff,background=0x000000ff;
    unsigned font=0,align=1,outline=0,shadow=0;bool shown=false,box=false,proportional=true,selectable=false;
};
struct ClientMessage {unsigned serial;std::string text;std::optional<unsigned> color;};
struct MapIcon {Position position;unsigned type=0,color=0,style=0;};
struct Checkpoint {Position position;float radius;bool inside=false;};
struct GameText {unsigned serial,style;Clock::time_point expires;std::string text;};
struct Gameplay {
    float health=100,armour=0,angle=0;
    unsigned skin=0,color=0xffffffffu,score=0,weapon=0,specialAction=0;
    int money=0;
    bool alive=true,controllable=true;
    Position spawn{1263.2261f,-1563.6696f,13.6910f};
    float spawnAngle=90.0f;
    unsigned spawnSkin=188;
    std::map<unsigned,unsigned> weapons;
    std::optional<Dialog> dialog;
    std::optional<LegacyDialog> legacyDialog;
    std::map<unsigned,PlayerTextDraw> textdraws;
    unsigned dialogSerial=0,gameTextSerial=0;
    std::optional<GameText> gameText;
    std::optional<Checkpoint> checkpoint;
    std::map<unsigned,MapIcon> mapIcons;
    std::map<unsigned,HudItem> hud;
    std::deque<ClientMessage> messages;
    unsigned messageSerial=0;
    Clock::time_point shot{};
};
int weaponSlot(unsigned weapon);
bool validText(const std::string& text,std::size_t limit,bool empty=false);
std::string hexText(const std::string& text);
}
