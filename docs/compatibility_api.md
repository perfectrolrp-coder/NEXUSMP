# Subconjunto de API de compatibilidad — RC2

Usar `#include <engine_compat>` para una gamemode Pawn nueva o migrada.
No es una copia ni reemplazo completo de a_samp/open.mp. Las funciones
anteriores de engine.inc siguen disponibles. Este subconjunto funciona con
el protocolo ME1 del motor; los nombres familiares facilitan la migración,
pero no agregan por sí solos el protocolo de juego legacy.

## Rutinas implementadas

| Grupo | Funciones |
|---|---|
| Cadenas (Pawn) | format, printf, strlen, strcmp, strcat, strfind, strmid, strval, valstr |
| Timers Pawn | SetTimerEx (i/d/f/b/c/s) |
| Tiempo Pawn | GetTickCount, gettime, getdate |
| Jugadores | GetPlayerState, IsPlayerInVehicle, IsPlayerInAnyVehicle, IsPlayerNPC, IsPlayerInRangeOfPoint, GetPlayerDistanceFromPoint, GetPlayerPing |
| Vehículos | CreateVehicle (7–9 argumentos), AddStaticVehicle/Ex, GetVehicleModel, Get/SetVehicleZAngle, Get/SetVehicleHealth, ChangeVehicleColor, SetVehicleToRespawn |
| Objetos | CreateObject (drawDistance opcional) |
| Mensajes | SendClientMessage, SendClientMessageToAll |
| Diálogos | ShowPlayerDialog, GetPlayerDialogID, OnDialogResponse |
| PlayerTextDraw | CreatePlayerTextDraw, Destroy, Show, Hide, SetString, Color, BoxColor, BackgroundColor, Font, Alignment, SetOutline, SetShadow, UseBox, SetProportional, SetSelectable, LetterSize, TextSize |

Lua tiene las nuevas consultas, vehículos, diálogos, mensajes y PlayerTextDraws.
Lua usa string.format y su propio runtime de timers; el SetTimerEx y las rutinas
de cadenas/tiempo de esta tabla están implementados en Pawn.

Format: %d, %i, %u, %x, %X, %b, %f, %s, %c, %% con ancho máximo 256,
precisión float máxima 12 y máximo 8192 celdas de salida. No acepta formato
dinámico con *, arrays, ni todas las extensiones de format de open.mp.
Cadenas de destino se escriben desempaquetadas. valstr no recibe tamaño:
el script debe proporcionar al menos 12 celdas para un entero. Rechaza
pack=true. Format y TimerEx resuelven referencias en memoria AMX acotada.
TimerEx copia hasta 16 argumentos (cadenas de hasta 512 bytes) al registrar,
sin arrays ni referencias mutables. gettime/getdate usan hora del host.
GetTickCount devuelve contador monotónico de 32 bits (puede desbordar).
GetPlayerPing es estimación inicial de la negociación ME1, no latencia continua.

Estados de jugador: 0 sin sesión, 1 vivo a pie, 2 conductor, 3 pasajero, 7 muerto.
No hay NPC; IsPlayerNPC devuelve false porque solo se crean
sesiones de clientes. Distancias 3D calculadas en el estado del motor.
Los IDs de objetos/vehículos son abstractos, no se asegura correspondencia
con catálogos de un juego. CreateVehicle añade respawnDelay de -1 (desactivado)
a 86400 segundos, medido desde la salida del último ocupante. Siren es
metadato, no se simula sonido o luz. El respawn restaura posición, orientación,
colores y salud; no genera callbacks adicionales. Salud 0..10000 es un dato,
no físicas ni explosiones. DrawDistance 0 usa radio global; si >0, adicionalmente
limita visibilidad del objeto al radio indicado. No hay mapas ni modelos GTA.

SendClientMessage/ToAll conserva color RGBA en la cola ME1, máximo 200 bytes;
si se pasan argumentos extra Pawn formatea el texto, de lo contrario es literal.
Lua recibe texto ya formateado. El puente opcional devuelve mensajes ASCII
blancos al host legacy (no transporta estilos).

ShowPlayerDialog: un diálogo por jugador, ID -1 lo cierra, IDs 0..32767;
6 estilos (0..5), título hasta 64, botones 32 c/u, cuerpo 4096 bytes, permite
LF/CR/tab. Se serializa en páginas con LDIALOG, y DRESP dispara OnDialogResponse
en lugar del callback OnEngineDialogResponse de RC1. Para listas se valida
índice (estilo 5 omite la cabecera), se permite cancelar con -1; se valida el
serial y se consume antes del callback. No transmitir contraseñas reales:
ME1 no tiene cifrado. Las respuestas DRESP son ASCII hasta 120 bytes.

PlayerTextDraw: 256 slots por jugador, IDs reutilizables 0..255; 65535
indica fallo. Coordenadas y estilo son metadatos del motor, texto <=255 bytes.
El comando PTD devuelve solamente los visibles y permite consultar todas las
páginas. No hay renderer, modelos preview, clics, sprites, selección interactiva,
TextDraw global ni replicación nativa de GTA. Los flags como selectable se
almacenan, no convierten el elemento en interactivo. Los PlayerTextDraws
están separados del HUD propio de RC1.

## Lo que no hace esta versión

No implementa plugins binarios de SA-MP, MySQL, sscanf, Streamer, YSF,
ColAndreas o FCNPC. No proporciona la ABI completa de a_samp ni sus
constantes/funciones/callbacks. El SDK propio mantiene el límite de 256 sesiones.
Nunca se instalan nativas ficticias que devuelvan éxito sin implementar una
operación. Para auditar imports usa tools/audit_amx.py; para .pwn,
tools/audit_source.py. Un import conocido solo confirma nombre, no compatibilidad.

El puente en bridge/README.md permite probar eventos con un servidor host
autorizado existente; no sustituye su transporte de juego.
