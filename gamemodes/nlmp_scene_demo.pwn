#include <engine>
#include <float>

main() {}

public OnGameModeInit()
{
    CreateObject(60001, 1261.2261, -1560.6696, 13.6910, 0.0, 0.0, 15.0);
    CreateObject(60001, 1266.2261, -1560.6696, 13.6910, 0.0, 0.0, -25.0);
    CreateObject(60002, 1263.2261, -1557.6696, 13.6910, 0.0, 0.0, 0.0);
    CreateVehicle(400, 1258.2261, -1562.6696, 13.6910, 25.0, 1, 3);
    EngineLog("NL-MP 3D scene ready");
    return 1;
}

public OnPlayerConnect(playerid)
{
    EngineSetSpawn(playerid, 188, 1263.2261, -1563.6696, 13.6910, 90.0);
    SpawnPlayer(playerid);
    EngineMessage(playerid, "NL-MP: /me, /do, /susurrar, /gritar.");
    return 1;
}

public OnPlayerText(playerid, const text[])
{
    EngineLog(text);
    return playerid >= 0;
}

public OnPlayerCommandText(playerid, const cmdtext[])
{
    if (cmdtext[1] == 'h') EngineMessage(playerid, "WASD, Q/E, rueda. /me /do /susurrar /gritar.");
    return 1;
}
