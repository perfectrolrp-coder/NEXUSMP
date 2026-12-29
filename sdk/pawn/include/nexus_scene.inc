#if defined _nexus_scene_included
    #endinput
#endif
#define _nexus_scene_included
#include <engine_compat>
#define INVALID_PICKUP (-1)
#define INVALID_3DTEXT_ID (Text3D:65535)
#define MAPICON_LOCAL (0)
#define MAPICON_GLOBAL (1)
#define MAPICON_LOCAL_CHECKPOINT (2)
#define MAPICON_GLOBAL_CHECKPOINT (3)
native CreatePickup(model,type,Float:x,Float:y,Float:z,virtualworld=0);
native DestroyPickup(pickupid);
native Text3D:Create3DTextLabel(const text[],color,Float:x,Float:y,Float:z,Float:drawDistance,virtualworld,testLOS=0);
native Delete3DTextLabel(Text3D:id);
native Update3DTextLabelText(Text3D:id,color,const text[]);
native SetPlayerCheckpoint(playerid,Float:x,Float:y,Float:z,Float:size);
native DisablePlayerCheckpoint(playerid);
native IsPlayerInCheckpoint(playerid);
native SetPlayerMapIcon(playerid,iconid,Float:x,Float:y,Float:z,markertype,color,style=MAPICON_LOCAL);
native RemovePlayerMapIcon(playerid,iconid);
native GameTextForPlayer(playerid,const text[],time,style);
native GameTextForAll(const text[],time,style);
forward OnPlayerPickUpPickup(playerid,pickupid);
forward OnPlayerEnterCheckpoint(playerid);
forward OnPlayerLeaveCheckpoint(playerid);
