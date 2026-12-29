#if defined _engine_compat_included
    #endinput
#endif
#define _engine_compat_included
#include <engine>
#include <float>

#define MAX_PLAYERS (256)
#define MAX_PLAYER_NAME (24)
#define INVALID_PLAYER_ID (65535)
#define INVALID_VEHICLE_ID (65535)
#define INVALID_PLAYER_TEXT_DRAW (PlayerText:65535)
#define PLAYER_STATE_NONE (0)
#define PLAYER_STATE_ONFOOT (1)
#define PLAYER_STATE_DRIVER (2)
#define PLAYER_STATE_PASSENGER (3)
#define PLAYER_STATE_WASTED (7)
#define DIALOG_STYLE_MSGBOX (0)
#define DIALOG_STYLE_INPUT (1)
#define DIALOG_STYLE_LIST (2)
#define DIALOG_STYLE_PASSWORD (3)
#define DIALOG_STYLE_TABLIST (4)
#define DIALOG_STYLE_TABLIST_HEADERS (5)

native format(output[], len, const fmt[], {Float,_}:...);
native printf(const fmt[], {Float,_}:...);
native strlen(const text[]);
native strcmp(const a[],const b[],bool:ignorecase=false,length=cellmax);
native strcat(dest[],const source[],maxlength=sizeof dest);
native strfind(const string[],const sub[],bool:ignorecase=false,pos=0);
native strmid(dest[],const source[],start,end, maxlength=sizeof dest);
native strval(const string[]);
native valstr(dest[],value,bool:pack=false);
native SetTimerEx(const callback[],interval,bool:repeat,const fmt[],{Float,_}:...);
native GetTickCount();
native gettime(&hour=0,&minute=0,&second=0);
native getdate(&year=0,&month=0,&day=0);
native GetPlayerState(playerid);
native bool:IsPlayerInVehicle(playerid,vehicleid);
native bool:IsPlayerInAnyVehicle(playerid);
native bool:IsPlayerNPC(playerid);
native bool:IsPlayerInRangeOfPoint(playerid,Float:range,Float:x,Float:y,Float:z);
native Float:GetPlayerDistanceFromPoint(playerid,Float:x,Float:y,Float:z);
native GetPlayerPing(playerid);
native GetVehicleModel(vehicleid);
native bool:GetVehicleZAngle(vehicleid,&Float:angle);
native bool:SetVehicleZAngle(vehicleid,Float:angle);
native bool:SendClientMessage(playerid,color,const text[],{Float,_}:...);
native bool:SendClientMessageToAll(color,const text[],{Float,_}:...);
native bool:ShowPlayerDialog(playerid,dialogid,style,const title[],const body[],const button1[],const button2[]);
native GetPlayerDialogID(playerid);
native PlayerText:CreatePlayerTextDraw(playerid,Float:x,Float:y,const text[]);
native bool:PlayerTextDrawDestroy(playerid,PlayerText:textid);
native bool:PlayerTextDrawShow(playerid,PlayerText:textid);
native bool:PlayerTextDrawHide(playerid,PlayerText:textid);
native bool:PlayerTextDrawSetString(playerid,PlayerText:textid,const text[],{Float,_}:...);
native bool:PlayerTextDrawColor(playerid,PlayerText:textid,color);
native bool:PlayerTextDrawBoxColor(playerid,PlayerText:textid,color);
native bool:PlayerTextDrawBackgroundColor(playerid,PlayerText:textid,color);
native bool:PlayerTextDrawFont(playerid,PlayerText:textid,font);
native bool:PlayerTextDrawAlignment(playerid,PlayerText:textid,alignment);
native bool:PlayerTextDrawSetOutline(playerid,PlayerText:textid,size);
native bool:PlayerTextDrawSetShadow(playerid,PlayerText:textid,size);
native bool:PlayerTextDrawUseBox(playerid,PlayerText:textid,bool:enabled);
native bool:PlayerTextDrawSetProportional(playerid,PlayerText:textid,bool:enabled);
native bool:PlayerTextDrawSetSelectable(playerid,PlayerText:textid,bool:enabled);
native bool:PlayerTextDrawLetterSize(playerid,PlayerText:textid,Float:x,Float:y);
native bool:PlayerTextDrawTextSize(playerid,PlayerText:textid,Float:x,Float:y);
forward OnDialogResponse(playerid,dialogid,response,listitem,const inputtext[]);

native AddStaticVehicle(modelid,Float:x,Float:y,Float:z,Float:angle,color1,color2);
native AddStaticVehicleEx(modelid,Float:x,Float:y,Float:z,Float:angle,color1,color2,respawn_delay,bool:addsiren=false);
native bool:SetVehicleToRespawn(vehicleid);
native bool:GetVehicleHealth(vehicleid,&Float:health);
native bool:SetVehicleHealth(vehicleid,Float:health);
native bool:ChangeVehicleColor(vehicleid,color1,color2);
