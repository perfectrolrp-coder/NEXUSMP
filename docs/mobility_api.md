# RC6 — Movilidad e inventario

Disponibles mediante #include <nexus> en Pawn y como funciones Lua.
El motor contiene su propia lógica de servidor, no una implementación
del transporte de GTA. Los nombres y convenciones de referencia de asientos,
ranuras y parámetros se contrastaron con la documentación pública de open.mp:
https://open.mp/docs/scripting/functions/GetPlayerVehicleSeat
https://open.mp/docs/scripting/resources/weaponslots
https://open.mp/docs/scripting/functions/SetVehicleParamsEx

## Vehículos

- GetPlayerVehicleSeat: -1 si no está en vehículo, 0 conductor, 1..7 pasajero.
  GetPlayerState: 1 a pie / 2 conductor / 3 pasajero / 7 muerto.
- NexusSetVehicleSeatCount: capacidad configurable 1..8 (incluye conductor),
  solo cuando vehículo vacío. Por defecto 4 para todos los modelos; no hay
  catálogo real de capacidades por modelo.
- PutPlayerInVehicle permite asignar asientos libres en la misma dimensión
  y teletransportar; no reentra callbacks. Un jugador no ocupa dos asientos.
- Set/GetVehicleParamsEx: engine, lights, alarm, doors, bonnet, boot,
  objective; -1 no establecido, 0 apagado/cerrado según parámetro, 1 activo.
  Get Pawn escribe 7 referencias válidas de una vez; Lua devuelve 7 valores.
  doors=1 bloquea ENTER desde cliente; script autorizado puede asignar
  asientos. Las demás banderas son estado de escena, no efectos gráficos.
  Respawn restablece banderas a -1.
- Set/GetVehicleNumberPlate: máximo 32 bytes, texto sin controles; conserva
  bytes extendidos. Pawn devuelve bool y exige buffer suficiente
  (por ejemplo, 33 celdas); Lua retorna string o nil. Sin renderización.
- Set/GetVehicleVelocity: vector en unidades de mundo/segundo
  (componentes finitos entre -500 y 500). El servidor integra la velocidad
  solicitada en pasos acotados a 0.25 s, frena al alcanzar los límites
  del mundo, actualiza a ocupantes y acepta velocidad cero para detener.
  POS del conductor interrumpe movimiento comandado y estima velocidad
  de dos muestras recientes (si no hay intervalo suficiente retorna cero).
  No es unidad por fotograma ni física GTA, no simula aceleración, ruedas,
  gravedad o colisión. No es anticheat.
- OnPlayerEnterVehicle(playerid, vehicleid, ispassenger) recibe la
  ocupación real tras entrada válida, 0/1 en Pawn y bool en Lua.
  OnPlayerExitVehicle recibe el vehículo que se acaba de dejar.
  Los desalojos implícitos no llaman estos callbacks.

## Inventario

- GetWeaponSlot: 0..12 para IDs soportados (0..46 sin 19..21);
  -1 si no válido. GivePlayerWeapon no acepta 0.
- GetPlayerWeaponData(playerid,slot,&weapon,&ammo) devuelve 1 si éxito,
  weapon=ammo=0 si ranura vacía. 0 en error sin modificar referencias.
  En Lua devuelve dos números en éxito, nil en fallo.
- La entrega de otra arma de la misma ranura reemplaza al ID anterior;
  la entrega del mismo ID acumula munición. Máximo 99999 por arma.
- Set/GetPlayerSpecialAction: estado del jugador; acepta 0..13, 20..25, 68.
  Se restablece en spawn. No simula postura, jetpack ni animaciones.

## Ejemplo Pawn (SDK)

    new v;
    public OnGameModeInit()
    {
        v = CreateVehicle(400, 0.0, 0.0, 0.0, 0.0, 1, 2);
        NexusSetVehicleSeatCount(v, 2);
        SetVehicleParamsEx(v, 1, 1, 0, 0, 0, 0, 0);
        return 1;
    }
    public OnPlayerEnterVehicle(playerid, vehicleid, ispassenger)
    {
        if (vehicleid == v && !ispassenger)
            SendClientMessage(playerid, -1, "Conductor");
        return 1;
    }

Para pruebas de extremo a extremo ver tests/mobility_integration.py (dos
gamemodes de prueba completas y tres clientes UDP). Pendiente de validar
Windows, clientes SA-MP/open.mp reales, la semántica exacta por variante y
renderización. No afirmar compatibilidad total.
