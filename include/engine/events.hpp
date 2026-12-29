#pragma once
#include <string>
#include <vector>
namespace engine {
struct Position {float x=0,y=0,z=0;};
enum class EventType { Connect, Disconnect, Position, Text, EnterVehicle, ExitVehicle, Spawn, Save, Death, Damage, Command, DialogResponse, LegacyDialogResponse, EnterDynamicCP, LeaveDynamicCP, DynamicPickup, StaticPickup, EnterCheckpoint, LeaveCheckpoint };
struct PlayerEvent {
    EventType type;
    unsigned playerId;
    std::string name;
    Position position;
    std::string detail; // disconnect reason or chat text
    unsigned entityId=0;
    float amount=0;
    unsigned response=0;
    int listitem=-1;
};
}
