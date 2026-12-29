#if defined _nexus_streamer_included
    #endinput
#endif
#define _nexus_streamer_included
#include <engine_compat>
#define INVALID_STREAMER_ID (0)
#define STREAMER_TYPE_OBJECT (0)
#define STREAMER_TYPE_PICKUP (1)
#define STREAMER_TYPE_CP (2)
#define STREAMER_TYPE_3D_TEXT_LABEL (5)
native CreateDynamicObject(modelid,Float:x,Float:y,Float:z,Float:rx,Float:ry,Float:rz,worldid=-1,interiorid=-1,playerid=-1,Float:streamdistance=300.0,Float:drawdistance=0.0,areaid=-1,priority=0);
native CreateDynamicPickup(modelid,type,Float:x,Float:y,Float:z,worldid=-1,interiorid=-1,playerid=-1,Float:streamdistance=200.0,areaid=-1,priority=0);
native Text3D:CreateDynamic3DTextLabel(const text[],color,Float:x,Float:y,Float:z,Float:drawdistance,attachedplayer=65535,attachedvehicle=65535,testlos=0,worldid=-1,interiorid=-1,playerid=-1,Float:streamdistance=200.0,areaid=-1,priority=0);
native CreateDynamicCP(Float:x,Float:y,Float:z,Float:size,worldid=-1,interiorid=-1,playerid=-1,Float:streamdistance=200.0,areaid=-1,priority=0);
native DestroyDynamicObject(objectid);
native DestroyDynamicPickup(pickupid);
native DestroyDynamic3DTextLabel(Text3D:id);
native DestroyDynamicCP(checkpointid);
native IsValidDynamicObject(objectid);
native IsValidDynamicPickup(pickupid);
native IsValidDynamic3DTextLabel(Text3D:id);
native IsValidDynamicCP(checkpointid);
native GetDynamicObjectPos(objectid,&Float:x,&Float:y,&Float:z);
native GetDynamicObjectRot(objectid,&Float:x,&Float:y,&Float:z);
native SetDynamicObjectPos(objectid,Float:x,Float:y,Float:z);
native SetDynamicObjectRot(objectid,Float:x,Float:y,Float:z);
native UpdateDynamic3DTextLabelText(Text3D:id,color,const text[]);
native Streamer_IsItemVisible(playerid,type,id);
native IsPlayerInDynamicCP(playerid,checkpointid);
forward OnPlayerEnterDynamicCP(playerid,checkpointid);
forward OnPlayerLeaveDynamicCP(playerid,checkpointid);
forward OnPlayerPickUpDynamicPickup(playerid,pickupid);

// NEXUS-MP extensions (RC9); not third-party Streamer natives.
native bool:NexusSetDynamicItemPosition(type,id,Float:x,Float:y,Float:z);
native bool:NexusGetDynamicItemPosition(type,id,&Float:x,&Float:y,&Float:z);
native bool:NexusSetDynamicItemScope(type,id,worldid,interiorid,playerid);
native bool:NexusGetDynamicItemScope(type,id,&worldid,&interiorid,&playerid);
native bool:NexusSetDynamicItemStreamDistance(type,id,Float:distance);
native Float:NexusGetDynamicItemStreamDistance(type,id);
native NexusCountVisibleDynamicItems(playerid,type=-1);
