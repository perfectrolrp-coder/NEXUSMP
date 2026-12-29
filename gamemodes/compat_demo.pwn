#include <engine_compat>
new PlayerText:statusDraw[MAX_PLAYERS];
new demoVehicle;
main(){}
public OnGameModeInit()
{
    demoVehicle=CreateVehicle(1,2.0,0.0,0.0,90.0,1,2,2,false);
    printf("RC2 legacy subset started. Vehicle %d",demoVehicle);
    return 1;
}
public OnPlayerConnect(playerid)
{
    new name[25];
    GetPlayerName(playerid,name,sizeof name);
    statusDraw[playerid]=CreatePlayerTextDraw(playerid,30.0,45.0,"Development server");
    PlayerTextDrawColor(playerid,statusDraw[playerid],0x88CCFFFF);
    PlayerTextDrawShow(playerid,statusDraw[playerid]);
    SendClientMessage(playerid,0x88CCFFFF,"Welcome, %s",name);
    ShowPlayerDialog(playerid,10,DIALOG_STYLE_LIST,"Sample options","Information\nTesting","Choose","Cancel");
    return 1;
}
public OnPlayerText(playerid,const text[])
{
    SendClientMessage(playerid,-1,"Engine received: %s",text);
    return 1;
}
public OnPlayerCommandText(playerid,const cmdtext[])
{
    if(!strcmp(cmdtext,"/info",true))
    {
        SendClientMessage(playerid,-1,"RC2 | Players: %d",GetPlayerCount());
        return 1;
    }
    return 0;
}
public OnDialogResponse(playerid,dialogid,response,listitem,const inputtext[])
{
    if(dialogid==10&&response&&listitem>=0)
    {
        SendClientMessage(playerid,-1,"Selected %d: %s",listitem,inputtext);
        PlayerTextDrawSetString(playerid,statusDraw[playerid],"Option: %d",listitem);
    }
    return 1;
}
public OnGameModeExit(){DestroyVehicle(demoVehicle);return 1;}
