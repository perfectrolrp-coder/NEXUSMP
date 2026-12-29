#if defined _me_bridge_host_inc
    #endinput
#endif
#define _me_bridge_host_inc
native HTTP(index, method, const url[], const data[], const callback[]);
native GetPlayerName(playerid,dest[],size);
native GetPlayerPos(playerid,&Float:x,&Float:y,&Float:z);
native IsPlayerConnected(playerid);
native IsPlayerNPC(playerid);
native SendClientMessage(playerid,color,const text[]);
native SetTimer(const callback[],interval,bool:repeat);
native KillTimer(timer);
native random(max);
native format(output[],len,const fmt[],{Float,_}:...);
native strlen(const text[]);
native strval(const text[]);
native strcmp(const a[],const b[],bool:ignorecase=false,length=cellmax);
forward OnFilterScriptInit();
forward OnFilterScriptExit();
forward OnPlayerConnect(playerid);
forward OnPlayerDisconnect(playerid,reason);
forward OnPlayerText(playerid,const text[]);
forward OnPlayerCommandText(playerid,const cmdtext[]);
#if BRIDGE_UI
native ShowPlayerDialog(playerid,dialogid,style,const title[],const body[],const button1[],const button2[]);
native GameTextForPlayer(playerid,const text[],time,style);
native GetTickCount();
forward OnDialogResponse(playerid,dialogid,response,listitem,const inputtext[]);
#endif
