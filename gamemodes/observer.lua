-- Example secondary Lua resource: doesn't interfere with Pawn's gamemode.
function OnGameModeInit() SetTimer("ObserverTick",3000,true) end
function ObserverTick() EngineLog("Lua observer | players="..GetPlayerCount()) end
function OnPlayerConnect(id,name) EngineLog("Lua observer | "..name);EngineMessage(id,"Lua observer activo") end
function OnPlayerSave(id) EngineLog("Lua observer saving "..GetPlayerName(id)) end
