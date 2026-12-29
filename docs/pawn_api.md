# API Pawn / AMX — base 0.4.0 y RC1

VM Pawn 3.10.11 real, celdas 32 bits, proceso x86-64. Se incluye compilador
de terceros y una gamemode original escrita para este motor. Se soportan
AMX 8/8 (O0/O1) y 9/10 (O2 de 3.10.11), comprimidos y no comprimidos.
main se ejecuta antes de OnGameModeInit. Nativas desconocidas se rechazan
explícitamente. Core estándar (sin property list) y float están registrados;
no hay carga automática de extensiones ni plugins SA-MP. Solo AMX de confianza.

## Nativas

La declaración exacta está en sdk/pawn/include/engine.inc.

| Función | Retorno / efecto |
| --- | --- |
| EngineLog(const text[]) / print(const text[]) | 1 si registra texto válido de hasta 300 caracteres |
| GetPlayerCount() | Sesiones activas |
| GetMaxPlayers() | Capacidad configurada |
| IsPlayerConnected(playerid) | bool |
| GetPlayerName(playerid, name[], size) | Longitud copiada; 0 si no existe |
| GetPlayerPos(playerid, &Float:x, &Float:y, &Float:z) | bool y escribe referencias |
| SetPlayerPos(playerid, Float:x, Float:y, Float:z) | bool, modifica posición interna |
| SetTimer(const callback[], interval, bool:repeat) | ID positivo, 0 si falla o no existe función pública |
| KillTimer(timerid) | bool |

Los nombres familiares no significan compatibilidad exacta con SA-MP. Los
nombres de jugadores se copian como string no empaquetado (máximo 256 celdas
indicadas de destino). Posiciones finitas, intervalo -20000 a 20000.
El cambio de script no provoca otro OnPlayerPosition ni réplica de red.

Timers: intervalos de 25 a 86400000 ms, hasta 128 por proceso, 16 vencimientos
por tick, no acumulan vencimientos atrasados. El callback Pawn se invoca
sin parámetros (en Lua se pasa su ID). Guardar el ID retornado para cancelarlo.
Nombre ASCII alfanumérico/guion bajo hasta 63 caracteres.

## Callbacks opcionales

    public OnGameModeInit()
    public OnGameModeExit()
    public OnPlayerConnect(playerid)
    public OnPlayerDisconnect(playerid, reason)
    public OnPlayerPosition(playerid, Float:x, Float:y, Float:z)
    public OnPlayerText(playerid, const text[])

Motivos de desconexión: 0 timeout, 1 salida voluntaria, 3 cierre del motor.
El jugador se elimina antes de la callback de desconexión, por lo que su
nombre ya no está disponible; guardar el dato si hace falta.
IDs reutilizables, no son identidad de cuenta. Valores de retorno de callbacks
no cancelan operaciones. OnPlayerText se ejecuta al recibir ME1 SAY, sin
difusión automática a otros clientes.

## Ejemplo

    #include <engine>
    main() { EngineLog("Motor iniciado"); }
    public OnPlayerConnect(playerid)
    {
        new name[25];
        GetPlayerName(playerid, name, sizeof(name));
        EngineLog(name);
        SetPlayerPos(playerid, 100.0, 200.0, 15.0);
        return 1;
    }

## Límites

Por defecto una gamemode por proceso; RC1 permite un runtime Lua adicional con dual_scripting=true. Cuota experimental de 200 000
opcodes por main/callback e imagen AMX hasta 16 MiB. Error al iniciar:
cierre explícito del motor. Error de ejecución detectado: se deshabilita
Pawn, se limpian timers y continúa la red. No se soporta sleep/reanudación.

No es sandbox: usar únicamente bytecode local de confianza. La validación
de cabecera y compactación no protege totalmente contra instrucciones
maliciosas. No implementar servidores públicos con esta versión.

## Entidades (0.4.0)
Las declaraciones exactas del SDK están en sdk/pawn/include/engine.inc.
Consulta entity_api.md para las nuevas funciones y semántica.

Nuevas nativas de perfil, combate, HUD, diálogos y SQLite: gameplay_api.md.

RC9 incorpora siete nativas propias para posición, ámbito, distancia y conteo de entidades dinámicas: docs/spatial_api.md.
