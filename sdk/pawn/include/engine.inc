#if defined _engine_included
    #endinput
#endif
#define _engine_included
// API experimental del motor 1.0.0-rc11. No es el include a_samp.
#define ENGINE_VERSION "1.0.0-rc11"
#define ENGINE_DISCONNECT_TIMEOUT (0)
#define ENGINE_DISCONNECT_QUIT (1)
#define ENGINE_DISCONNECT_SHUTDOWN (3)

native EngineLog(const text[]);
native print(const text[]);
native GetPlayerCount();
native GetMaxPlayers();
native bool:IsPlayerConnected(playerid);
native GetPlayerName(playerid, name[], size);
native bool:GetPlayerPos(playerid, &Float:x, &Float:y, &Float:z);
native bool:SetPlayerPos(playerid, Float:x, Float:y, Float:z);
native SetTimer(const callback[], interval, bool:repeat);
native bool:KillTimer(timerid);

forward OnGameModeInit();
forward OnGameModeExit();
forward OnPlayerConnect(playerid);
forward OnPlayerDisconnect(playerid, reason);
forward OnPlayerPosition(playerid, Float:x, Float:y, Float:z);
forward OnPlayerText(playerid, const text[]);


// Entity API (experimental; not the complete SA-MP API).
native CreateVehicle(modelid, Float:x, Float:y, Float:z, Float:angle, color1, color2, respawn_delay=-1, bool:addsiren=false);
native bool:DestroyVehicle(vehicleid);
native bool:IsValidVehicle(vehicleid);
native bool:GetVehiclePos(vehicleid, &Float:x, &Float:y, &Float:z);
native bool:SetVehiclePos(vehicleid, Float:x, Float:y, Float:z);
native CreateObject(modelid, Float:x, Float:y, Float:z, Float:rx, Float:ry, Float:rz, Float:drawDistance=Float:0);
native bool:DestroyObject(objectid);
native bool:IsValidObject(objectid);
native bool:GetObjectPos(objectid, &Float:x, &Float:y, &Float:z);
native bool:SetObjectPos(objectid, Float:x, Float:y, Float:z);
native bool:SetPlayerVirtualWorld(playerid, worldid);
native bool:SetPlayerInterior(playerid, interiorid);
native GetPlayerVirtualWorld(playerid);
native GetPlayerInterior(playerid);
native bool:SetVehicleVirtualWorld(vehicleid, worldid);
native bool:LinkVehicleToInterior(vehicleid, interiorid);
native GetVehicleVirtualWorld(vehicleid);
native GetVehicleInterior(vehicleid);
native bool:SetObjectVirtualWorld(objectid, worldid);
native bool:SetObjectInterior(objectid, interiorid);
native GetObjectVirtualWorld(objectid);
native GetObjectInterior(objectid);
native GetPlayerVehicleID(playerid);
native GetVehicleDriver(vehicleid);
native bool:PutPlayerInVehicle(playerid, vehicleid, seatid);
native bool:RemovePlayerFromVehicle(playerid);
forward OnPlayerEnterVehicle(playerid, vehicleid, ispassenger);
forward OnPlayerExitVehicle(playerid, vehicleid);

// Gameplay, UI and storage API
native bool:SetPlayerHealth(playerid, Float:value);
native bool:GetPlayerHealth(playerid, &Float:value);
native bool:SetPlayerArmour(playerid, Float:value);
native bool:GetPlayerArmour(playerid, &Float:value);
native bool:SetPlayerFacingAngle(playerid, Float:value);
native bool:GetPlayerFacingAngle(playerid, &Float:value);
native bool:SetPlayerSkin(playerid, value);
native GetPlayerSkin(playerid);
native bool:SetPlayerColor(playerid, value);
native GetPlayerColor(playerid);
native bool:SetPlayerScore(playerid, value);
native GetPlayerScore(playerid);
native bool:GivePlayerMoney(playerid, amount);
native bool:ResetPlayerMoney(playerid);
native bool:TogglePlayerControllable(playerid, bool:enabled);
native bool:SpawnPlayer(playerid);
native bool:GivePlayerWeapon(playerid, weaponid, ammo);
native bool:SetPlayerArmedWeapon(playerid, weaponid);
native bool:ResetPlayerWeapons(playerid);
native bool:EngineDamagePlayer(playerid, attackerid, Float:amount);
native bool:EngineSetSpawn(playerid, skin, Float:x, Float:y, Float:z, Float:angle);
native bool:EngineMessage(playerid, const message[]);
native bool:EngineShowDialog(playerid, dialogid, const title[], const body[]);
native bool:EngineSetHUD(playerid, itemid, Float:x, Float:y, const text[]);
native bool:EngineRemoveHUD(playerid, itemid);
native GetPlayerMoney(playerid);
native GetPlayerWeapon(playerid);
native bool:IsPlayerAlive(playerid);
native GetPlayerAmmo(playerid);
native bool:StoreSet(const key[], const value[]);
native bool:StoreGet(const key[], output[], size);
native bool:StoreDelete(const key[]);
forward OnPlayerSpawn(playerid);
forward OnPlayerSave(playerid);
forward OnPlayerDeath(playerid, killerid, reason);
forward OnPlayerDamage(playerid, attackerid, Float:amount);
forward OnPlayerCommandText(playerid, const cmdtext[]);
forward OnEngineDialogResponse(playerid, dialogid, response, const inputtext[]);
