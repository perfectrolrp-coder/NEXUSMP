-- Gamemode local de demostracion. API experimental del motor 1.0.0-rc1.
local timer, vehicle, object

function OnGameModeInit()
    EngineLog("Demo Lua iniciada")
    if StoreSet("demo.lua", "ready") then EngineLog("SQLite listo") end
    timer = SetTimer("Heartbeat", 1000, true)
    vehicle = CreateVehicle(400, 102, 200, 15, 90, 1, 3)
    object = CreateObject(1257, 108, 200, 15, 0, 0, 0)
    EngineLog("Escena de prueba creada: vehiculo " .. vehicle .. ", objeto " .. object)
end

function Heartbeat(timerId)
    EngineLog("Heartbeat: " .. GetPlayerCount() .. " jugadores")
end

function OnPlayerConnect(playerId, name)
    EngineLog("Conectado: " .. name .. " | id=" .. playerId)
    EngineSetSpawn(playerId, 188, 1263.2261, -1563.6696, 13.6910, 90)
    SpawnPlayer(playerId)
    GivePlayerMoney(playerId, 100)
    SetPlayerArmour(playerId, 25)
    EngineSetHUD(playerId, 1, 0.05, 0.05, "Multiplayer Engine | Lua")
    EngineMessage(playerId, "Bienvenido. Prueba /help.")
    EngineShowDialog(playerId, 1, "Bienvenido", "Prototipo local del motor")
end

function OnPlayerDisconnect(playerId, reason, name)
    EngineLog("Desconectado: " .. name .. " | " .. reason)
end

function OnPlayerPosition(playerId, x, y, z)
    EngineLog("Posicion actualizada por jugador " .. playerId)
end

function OnPlayerText(playerId, message)
    EngineLog(GetPlayerName(playerId) .. ": " .. message)
end

function OnPlayerEnterVehicle(id, vid)
    EngineLog("Jugador " .. id .. " entro al vehiculo " .. vid)
end
function OnPlayerExitVehicle(id, vid)
    EngineLog("Jugador " .. id .. " salio del vehiculo " .. vid)
end
function OnGameModeExit()
    if vehicle then DestroyVehicle(vehicle) end
    if object then DestroyObject(object) end
    if timer then KillTimer(timer) end
    EngineLog("Demo Lua finalizada")
end

function OnPlayerCommandText(playerId, command)
    if command=="/help" then EngineMessage(playerId,"Comandos: /help; consulta PROFILE para tu perfil")
    else EngineMessage(playerId,"Comando recibido.") end
end
function OnEngineDialogResponse(playerId, dialogId, response, text)
    if dialogId==1 and response==1 then EngineMessage(playerId,"Dialogo confirmado.") end
    if text~="" then EngineLog(text) end
end
