# API de jugadores, interfaz y persistencia — 1.0.0-rc1

El SDK propio se importa con `#include <engine>` en Pawn. Lua expone las
mismas operaciones como funciones globales. Las nativas nuevas se suman
a la API de la 0.4.0; no sustituyen a `a_samp` ni a `open.mp`.

| Operación | Funciones |
|---|---|
| Apariencia | Set/GetPlayerSkin, Set/GetPlayerFacingAngle, Set/GetPlayerColor |
| Estado | Set/GetPlayerHealth, Set/GetPlayerArmour, IsPlayerAlive, TogglePlayerControllable |
| Economía | GivePlayerMoney, GetPlayerMoney, ResetPlayerMoney, Set/GetPlayerScore |
| Spawn | EngineSetSpawn(id,skin,x,y,z,angle), SpawnPlayer(id) |
| Inventario | GivePlayerWeapon(id,weapon,ammo), SetPlayerArmedWeapon(id,weapon), GetPlayerWeapon, GetPlayerAmmo, ResetPlayerWeapons |
| Daño | EngineDamagePlayer(victim,attacker,amount) (256 = sin atacante) |
| Mensajería | EngineMessage(id,text) |
| Diálogo | EngineShowDialog(id,dialogId,title,body) |
| HUD | EngineSetHUD(id,itemId,x,y,text), EngineRemoveHUD(id,itemId) |
| SQLite | StoreSet(key,value), StoreGet(key), StoreDelete(key) |

Pawn: los getters Float de salud, armadura y ángulo toman un parámetro
Float por referencia y devuelven bool. StoreGet(key,output,size) devuelve
bool y escribe el valor completo o falla (sin truncarlo). Lua: getters
devuelven directamente valores; nombre/estado inválido puede ser nil o 0
según función. GetPlayerColor devuelve entero de 32 bits (celda con signo
en Pawn); Lua usa valor no negativo 0..4294967295.

## Modelo de jugador

- Jugadores conectan vivos por compatibilidad con ME1 anterior. La gamemode puede
  establecer su spawn y usar SpawnPlayer, o llamar SetPlayerHealth(id,0) para exigir
  posteriormente una solicitud SPAWN.
- Salud y armadura: 0..100. Skin: ID abstracto 0..65535, sin assets ni mapeos.
  Ángulo: 0..menos de 360. Dinero: +/- 1,000,000,000; puntuación 0..1,000,000,000.
- Spawn reinicia salud, armadura, armas y posición; conserva dinero, score,
  dimensión y HUD. Un jugador muerto no puede moverse mediante POS ni atacar.
- Inventario de hasta 16 tipos (IDs abstractos 1..63) con 1..99999 unidades por tipo.
  El cliente puede seleccionar solo un tipo concedido por scripting (0 desarmado).
- TogglePlayerControllable congela el movimiento y ataque por protocolo.
  El scripting aún puede teleportar o modificar el estado.
- EngineDamagePlayer consume primero armadura, luego salud y libera vehículo
  al morir. Cambios por API son silenciosos para evitar reentrada de VMs.
- Con `combat=true` en config, ATTACK es una simulación experimental: 25 puntos
  por acción, distancia de 30 unidades, 500 ms de cooldown, dimensión común,
  objetivo distinto, munición y jugadores vivos. No hay balística, colisión,
  verificación de línea de visión, físicas, ni anticheat completo. Desactivado
  por defecto. Los IDs no corresponden necesariamente a armas de GTA.

## Callbacks

| Evento | Pawn | Lua |
|---|---|---|
| Respawn a petición del cliente | OnPlayerSpawn(id) | OnPlayerSpawn(id) |
| Antes de desconectar (datos todavía disponibles) | OnPlayerSave(id) | OnPlayerSave(id) |
| Daño por ATTACK | OnPlayerDamage(id,attacker,Float:amount) | OnPlayerDamage(id,attacker,amount) |
| Muerte por ATTACK | OnPlayerDeath(id,killer,reason=0) | OnPlayerDeath(id,killer) |
| Comando | OnPlayerCommandText(id,const cmdtext[]) | OnPlayerCommandText(id,cmdtext) |
| Respuesta a diálogo | OnEngineDialogResponse(id,dialog,response,const inputtext[]) | OnEngineDialogResponse(id,dialog,response,inputtext) |

OnPlayerDisconnect conserva el contrato anterior: en ese evento la sesión
ya no existe. No hay valores de retorno de callbacks interpretados como
veto de operaciones. El estado se modifica antes de emitir el callback.

## UI

Los datos de UI son independientes del renderer del cliente. Cada jugador dispone
de hasta 32 mensajes de 200 bytes con secuencias crecientes; los antiguos se descartan.
Un diálogo activo por jugador, ID 0..65535, título <=64 bytes, cuerpo <=320 bytes.
Una respuesta requiere el serial correcto y solo se acepta una vez.
HUD: hasta 32 textos por jugador, IDs 0..65535, coordenadas normalizadas 0..1,
120 bytes por texto. Reemplazar el mismo ID actualiza su texto y posición.
Los textos no permiten controles ASCII ni saltos de línea. No hay interfaz gráfica,
estilos, fuentes específicas, TextDraws completos ni menú de selección SA-MP.

## Persistencia

Configurar storage_path (p. ej. data/demo.sqlite). Opcional storage_library
apunta a la biblioteca SQLite confiable. Para Linux x86-64 se incluye
libsqlite3.so.0, con aviso de licencia en third_party/sqlite.
En Windows se necesita una DLL SQLite de 64 bits provista por el administrador.
El motor abre o crea la tabla engine_kv y usa sentencias parametrizadas.
Claves: 1..96 caracteres ASCII alfanuméricos, _, :, ., -; valores <=512 bytes
sin NUL. Escrituras individuales SQLite autocommit; no hay API SQL arbitraria
ni transacciones de varias operaciones. Storage desactivado si no hay ruta.
El get de Lua devuelve nil y el de Pawn false ante ausencia o error.
Delete de una clave inexistente es exitoso si la operación SQL lo es.

No hay autenticación de cuentas, guardado automático ni identidad vinculada
al nombre de red. No guardar datos sensibles en las demos: la sesión nativa
es un token temporal sin cifrado, no una cuenta de usuario autenticada.
Las escrituras son sincrónicas y pueden frenar el tick (timeout de lock 100 ms).
Usar gamemodes y plugins confiables en desarrollo local.

## Dual scripting

Opcional `dual_scripting=true` y configurar pawn_script y lua_script.
Primero inicia Pawn, luego Lua; los eventos se entregan en ese orden.
Cada VM tiene sus propios timers y presupuesto de instrucciones.
Comparten mundo y almacenamiento: los scripts deben coordinar sus IDs,
claves y escrituras. No es aislamiento de privilegios. La demo observer.lua
actúa como observador para no sobrescribir el spawn de Pawn.

## RC6: inventario por ranuras
GetPlayerWeaponData y GetWeaponSlot están disponibles. Solo una entrada por
ranura; dar otro ID del mismo slot reemplaza el anterior, dar el mismo
suma munición (hasta 99999). Los IDs de arma no válidos se rechazan.
GetPlayerSpecialAction/SetPlayerSpecialAction exponen metadata, no animaciones.
Ver mobility_api.md.
