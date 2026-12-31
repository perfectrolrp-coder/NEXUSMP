#include <engine>
#include <float>

new gTimer, gVehicle, gObject;

main()
{
    print("Pawn main ejecutado");
}
public OnGameModeInit()
{
    EngineLog("Gamemode Pawn iniciada");
    gTimer = SetTimer("Heartbeat", 1000, true);
    gVehicle = CreateVehicle(400, 152.0, 250.0, 20.0, 90.0, 1, 3);
    gObject = CreateObject(1257, 158.0, 250.0, 20.0, 0.0, 0.0, 0.0);
    EngineLog("Escena de prueba creada");
    if (StoreSet("demo.pawn", "ready")) EngineLog("SQLite listo");
    return 1;
}
forward Heartbeat();
public Heartbeat()
{
    EngineLog("Timer Pawn activo");
    return 1;
}
public OnPlayerConnect(playerid)
{
    new name[25];
    GetPlayerName(playerid, name, sizeof(name));
    EngineLog("Jugador conectado:");
    EngineLog(name);
    EngineSetSpawn(playerid, 188, 1263.2261, -1563.6696, 13.6910, 90.0);
    SpawnPlayer(playerid);
    GivePlayerMoney(playerid, 100);
    SetPlayerArmour(playerid, 25.0);
    EngineSetHUD(playerid, 1, 0.05, 0.05, "Multiplayer Engine | Pawn");
    EngineMessage(playerid, "Bienvenido. Prueba /help.");
    EngineShowDialog(playerid, 1, "Bienvenido", "Prototipo local del motor");

    return 1;
}
public OnPlayerDisconnect(playerid, reason)
{
    if (reason == ENGINE_DISCONNECT_SHUTDOWN)
        EngineLog("Jugador desconectado por cierre");
    else if (reason == ENGINE_DISCONNECT_TIMEOUT)
        EngineLog("Jugador desconectado por timeout");
    else
        EngineLog("Jugador desconectado");
    return playerid >= 0;
}
public OnPlayerPosition(playerid, Float:x, Float:y, Float:z)
{
    new Float:sum = x+y+z;
    if (sum != 0.0) EngineLog("Posicion recibida");
    return playerid >= 0;
}
public OnPlayerText(playerid, const text[])
{
    EngineLog(text);
    return playerid >= 0;
}
public OnPlayerEnterVehicle(playerid, vehicleid, ispassenger)
{
    if (!ispassenger && playerid >= 0 && vehicleid > 0) EngineLog("Conductor entro al vehiculo");
    return 1;
}
public OnPlayerExitVehicle(playerid, vehicleid)
{
    if (playerid >= 0 && vehicleid > 0) EngineLog("Conductor salio del vehiculo");
    return 1;
}
public OnGameModeExit()
{
    if (gTimer) KillTimer(gTimer);
    if (gVehicle) DestroyVehicle(gVehicle);
    if (gObject) DestroyObject(gObject);
    EngineLog("Gamemode Pawn finalizada");
    return 1;
}

public OnPlayerCommandText(playerid, const cmdtext[])
{
    if (cmdtext[0]=='/' && cmdtext[1]=='h')
        EngineMessage(playerid, "Comandos: /help, /profile (consulta PROFILE del cliente)");
    else EngineMessage(playerid, "Comando recibido.");
    return 1;
}
public OnEngineDialogResponse(playerid, dialogid, response, const inputtext[])
{
    if (dialogid==1 && response) EngineMessage(playerid, "Dialogo confirmado.");
    if (inputtext[0]) EngineLog(inputtext);
    return 1;
}
