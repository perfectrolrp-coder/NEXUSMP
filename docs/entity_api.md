# API del mundo y entidades — 0.4.0

Esta versión crea estado del mundo en C++20, compartido por Pawn y Lua.
No contiene modelos originales de GTA, mapas ni representación gráfica.
Los IDs de modelo son identificadores numéricos genéricos; el motor
no verifica que exista el recurso visual.

## Nativas disponibles en ambos lenguajes

| Función | Efecto |
| --- | --- |
| CreateVehicle(model,x,y,z,angle,color1,color2) | Crea y devuelve ID, 0 en error |
| DestroyVehicle(id) | Destruye, libera conductor |
| IsValidVehicle(id) | Valida existencia |
| GetVehiclePos(id,...)/SetVehiclePos(id,x,y,z) | Lee/modifica posición; mueve conductor al cambiar posición |
| CreateObject(model,x,y,z,rx,ry,rz) | Crea y devuelve ID, 0 en error |
| DestroyObject(id) / IsValidObject(id) | Elimina/valida |
| GetObjectPos(id,...)/SetObjectPos(id,x,y,z) | Lee/modifica posición |
| SetPlayerVirtualWorld(id,w)/GetPlayerVirtualWorld(id) | Mundo de jugador |
| SetPlayerInterior(id,i)/GetPlayerInterior(id) | Interior de jugador |
| SetVehicleVirtualWorld(id,w)/GetVehicleVirtualWorld(id) | Mundo de vehículo |
| LinkVehicleToInterior(id,i)/GetVehicleInterior(id) | Interior de vehículo |
| SetObjectVirtualWorld(id,w)/GetObjectVirtualWorld(id) | Mundo de objeto |
| SetObjectInterior(id,i)/GetObjectInterior(id) | Interior de objeto |
| GetPlayerVehicleID(id) | ID de vehículo, 0 sin vehículo |
| GetVehicleDriver(id) | ID del conductor, -1 sin conductor/inválido |
| PutPlayerInVehicle(playerid,vehicleid,seatid) | Asiento disponible y misma dimensión |
| RemovePlayerFromVehicle(playerid) | Libera su asiento |

Retornos bool para operaciones de cambio/validación; getters de dimensión
devuelven -1 en Pawn o nil en Lua si la entidad no existe.
GetVehiclePos/GetObjectPos usan referencias Float: en Pawn (bool) y
retornan tres números en Lua (nil si no existe).
Lua también incluye GetMaxPlayers e IsPlayerConnected en 0.4.0.
Las declaraciones exactas de Pawn están en sdk/pawn/include/engine.inc.

No son funciones idénticas a las de SA-MP. RC6 añade pasajeros, respawn
por vacancia y velocidad cinemática; las sirenas son estado descriptivo y
no existe simulación física completa ni selección de asientos por modelo.

## Valores y límites

- 512 vehículos y 4096 objetos activos. IDs desde 1, por tipo, monotónicos
  hasta 1 000 000 por proceso (no se reciclan en esta versión).
- Modelos enteros 1..65535, coordenadas finitas -20000..20000;
  ángulos de rotación -360..360, colores de vehículo -1..255.
- Dimensiones: mundo 0..1 000 000, interior 0..255, por defecto (0,0).
- Jugadores virtuales mantienen IDs de sesión 0..max_players-1 reutilizables.
- stream_distance en la configuración (50..1500, predeterminado 300).
  Radio euclidiano 3D; dimensión exacta y dentro del radio.
- Colores, ángulo y modelo son estado descriptivo; no se renderizan.

## Ocupación del vehículo

Una sesión ocupa un único asiento; el asiento 0 es conductor. La capacidad
por defecto es cuatro asientos; NexusSetVehicleSeatCount permite 1..8 antes
de ocuparlo. Solo ENTER/EXIT de clientes generan los callbacks de entrada y
salida. Los clientes deben estar a distancia <=5, misma dimensión y puerta
no bloqueada; el script puede colocar a un jugador en un asiento libre.
Solo el conductor puede enviar POS en vehículo. Todos los pasajeros se
desplazan con el vehículo sin aceptar POS propio. SetPlayerPos por script
desaloja el asiento. Cambiar la dimensión del vehículo, destruirlo o
respawnearlo desaloja a todos; desconectar un jugador libera su asiento.
El respawn automático comienza cuando no queda ningún ocupante.
Ver docs/mobility_api.md para las nuevas funciones y restricciones.

## Callbacks

Pawn:
    public OnPlayerEnterVehicle(playerid, vehicleid, ispassenger)
    public OnPlayerExitVehicle(playerid, vehicleid)

Lua:
    function OnPlayerEnterVehicle(playerid, vehicleid, ispassenger)
    function OnPlayerExitVehicle(playerid, vehicleid)

ispassenger es 0/1 en Pawn y booleano en Lua. Se emiten tras ENTER/EXIT válidos de ME1. No se
emiten en acciones de scripting ni liberaciones implícitas; esto evita
reentrancia de la máquina virtual. Desconexiones emiten OnPlayerDisconnect.
Los valores de retorno no cancelan la operación.

## Ejemplo

    #include <engine>
    new v;
    main() {}
    public OnGameModeInit()
    {
        v = CreateVehicle(400, 2.0, 0.0, 0.0, 90.0, 1, 3);
        CreateObject(1257, 8.0, 0.0, 0.0, 0.0, 0.0, 0.0);
        return 1;
    }
    public OnPlayerConnect(playerid)
    {
        SetPlayerPos(playerid, 0.0, 0.0, 0.0);
        return 1;
    }

Para Lua la sintaxis equivalente (argumentos numéricos):

    function OnGameModeInit()
        local v = CreateVehicle(400, 2, 0, 0, 90, 1, 3)
        CreateObject(1257, 8, 0, 0, 0, 0, 0)
    end

Para probar ambos runtimes, las gamemodes demo incluidas crean una escena,
y el cliente tools/native_client.py acepta la opción --drive.
