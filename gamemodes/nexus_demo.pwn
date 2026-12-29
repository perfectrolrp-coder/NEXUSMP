#include <nexus>
new objectid, checkpoint, pickup;
main(){}
public OnGameModeInit()
{
    new number,Float:decimal,text[32];
    assert(!sscanf("25 1.5 NEXUS MP","ifs[32]",number,decimal,text));
    assert(number==25 && decimal==1.5 && !strcmp(text,"NEXUS MP"));
    objectid=CreateDynamicObject(1234,10.0,0.0,0.0,0.0,0.0,0.0);
    checkpoint=CreateDynamicCP(5.0,0.0,0.0,2.0);
    pickup=CreateDynamicPickup(1240,1,8.0,0.0,0.0);
    assert(objectid && checkpoint && pickup);
    EngineLog("NEXUS_DEMO_READY");
    return 1;
}
public OnPlayerEnterDynamicCP(playerid,checkpointid)
{
    if(checkpointid==checkpoint) SendClientMessage(playerid,-1,"Checkpoint");
    return 1;
}
public OnPlayerPickUpDynamicPickup(playerid,pickupid)
{
    if(pickupid==pickup) SendClientMessage(playerid,-1,"Pickup");
    return 1;
}
