# API de scripting (Lua 5.4): base 0.4.0 y RC1

## Ejecución
El archivo indicado por `lua_script` se carga como texto y se interpreta
con la VM Lua 5.4. Una única gamemode por proceso. Las funciones globales
de Lua se buscan por nombre exacto. El contrato no es idéntico al de SA-MP
ni de otros frameworks; los nombres familiares facilitan una futura migración.

## Funciones nativas

| Función | Retorno |
| --- | --- |
| `EngineLog(text)` | No retorna valores; imprime hasta 300 bytes |
| `GetPlayerCount()` | Número de sesiones actuales |
| `GetPlayerName(id)` | Nombre o nil si no existe |
| `GetPlayerPos(id)` | x, y, z o nil si no existe |
| `SetPlayerPos(id,x,y,z)` | true si cambió la posición; false si inválida |
| `SetTimer(nombre, intervaloMs, repetir)` | ID positivo, 0 si falla |
| `KillTimer(id)` | true si existía y se canceló |

`SetTimer`: nombre global ASCII de hasta 64 caracteres (letras, cifras o _),
intervalo entero 25 a 86400000 ms, `repetir` booleano. Hasta 128 timers por
gamemode; los IDs son específicos del proceso. Cada callback de timer recibe
su ID. Si el nombre no corresponde a una función, no ejecuta nada.
La precisión está limitada por los ticks de motor y la carga.
El motor procesa hasta 16 vencimientos por tick. Los repetitivos saltan
vencimientos atrasados: no intentan recuperar todos los ticks perdidos.

## Callbacks opcionales
| Callback | Cuándo se invoca |
| --- | --- |
| `OnGameModeInit()` | Después de cargar el script |
| `OnGameModeExit()` | Cierre normal tras desconectar sesiones |
| `OnPlayerConnect(id,name)` | Tras registrar una sesión |
| `OnPlayerDisconnect(id,reason,name)` | Tras eliminar sesión; reason: quit, timeout, shutdown |
| `OnPlayerPosition(id,x,y,z)` | Tras procesar una posición del cliente |
| `OnPlayerText(id,text)` | Al recibir ME1 SAY autenticado por token |

En desconexión, GetPlayerName(id) y GetPlayerPos(id) ya retornan nil; usar
el argumento name. El ID puede reutilizarse en una sesión posterior; no es
identidad persistente. No almacenar IDs como identidad de cuenta.
Cambios de posición por SetPlayerPos no emiten OnPlayerPosition; no hay eco
de red automático. El cliente de prueba puede leerlos con GETPOS.
Los callbacks no pueden rechazar operaciones mediante su valor de retorno.
OnPlayerText no difunde texto por red todavía.

## Ejemplo

```lua
local counter = 0

function OnGameModeInit()
    SetTimer("Tick", 1000, true)
end

function Tick(id)
    counter = counter + 1
    EngineLog("Tick " .. counter)
    if counter == 5 then KillTimer(id) end
end

function OnPlayerConnect(id, name)
    EngineLog("Hola " .. name)
    SetPlayerPos(id, 100, 200, 15)
end
```

## Límites del runtime
Incluye bibliotecas base, math, table y string, con varias operaciones
excluidas. Sin io, os, package, coroutine, debug, carga dinámica de scripts,
pcall ni xpcall. La carga inicial acepta únicamente texto, no bytecode.
El runtime dispone de 16 MiB asignables por Lua y un hook de 100 000
instrucciones por llamada protegida. No garantiza límites de tiempo para
funciones nativas. Al fallar una llamada, se desactiva el script y se eliminan
sus temporizadores; el protocolo nativo sigue funcionando.
No se ejecuta OnGameModeExit si el script ya está desactivado.
No es un sandbox: utilizar solo archivos y DLL/SO confiables.

## Entidades (0.4.0)
Las funciones de vehículos, objetos, mundos e interiores y los callbacks
de ocupación están documentados en entity_api.md.

Para las nuevas nativas y la ejecución dual opt-in, consulta gameplay_api.md.
