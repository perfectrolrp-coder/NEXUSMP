# ME1 — protocolo experimental
UDP IPv4, texto ASCII y máximo 256 bytes por mensaje nativo. Sin cifrado.
La sesión queda vinculada al origen IP:puerto. El cliente debe usar el mismo socket.
No hay garantía de orden o entrega. No existe recuperación automática de una
respuesta WELCOME perdida; se puede reconectar tras caducidad o cierre.

Cliente → servidor:
| Paquete | Respuesta correcta |
| --- | --- |
| ME1 HELLO Nombre | ME1 CHALLENGE reto |
| ME1 JOIN reto | ME1 WELCOME id token |
| ME1 PING token | ME1 PONG |
| ME1 POS token x y z | ME1 OK |
| ME1 GETPOS token | ME1 POSITION x y z |
| ME1 SAY token texto | ME1 OK |
| ME1 QUIT token | ME1 BYE |

Nombre: 3–24 caracteres ASCII alfanuméricos o guion bajo; sin duplicados
ignorando mayúsculas. ID reutilizable entre 0 y max_players-1.
Reto y token: valores aleatorios hexadecimales experimentales.
Los retos vencen a los cinco segundos, y las posiciones deben ser finitas en
el intervalo [-20000, 20000]. Los errores válidos comienzan con ME1 ERR.
Las conexiones de otros protocolos no pueden interpretar estos paquetes.

ME1 SAY acepta de 1 a 120 caracteres ASCII imprimibles, con contenido no vacío.
Se emite OnPlayerText a la gamemode; en esta versión no se difunde a otros clientes.
Los mensajes de v0.1.0 permanecen válidos.

## Entidades y dimensiones (0.4.0)

| Solicitud | Respuesta |
| --- | --- |
| ME1 STATE token | ME1 STATE world interior vehicleId |
| ME1 VIEW token cursor | ME1 VIEW next world interior count seguido de count renglones |
| ME1 ENTER token vehicleId [seat] | ME1 OK o ME1 ERR VEHICLE_UNAVAILABLE |
| ME1 EXIT token | ME1 OK o ME1 ERR NOT_IN_VEHICLE |

VIEW es una consulta, no un broadcast. Empieza con cursor 0; next=0
indica última página. En caso contrario consulta again con next. Los
cursores son claves ordenadas: jugadores id+1, vehículos 257+id y
objetos 1000257+id. Máximo cursor válido 2000257. Hasta 16 filas por
respuesta, límite de cuerpo 1080 bytes, total <=1200 bytes. Filas:

    P playerId name x y z vehicleId
    V vehicleId model x y z angle color1 color2 driverId
    O objectId model x y z rx ry rz

Coordenadas a dos decimales. El jugador que consulta no aparece en P.
driverId=-1 si no hay conductor; vehicleId=0 si no ocupa un vehículo.
Se filtra misma dimensión y distancia 3D usando stream_distance.
La consulta no expone tokens. Las sesiones pueden cambiar entre peticiones;
no existe snapshot atómico multipágina. Reconstruir la lista con cursor 0
periódicamente y reconciliar IDs. No hay replicación push ni retransmisión.
Un cliente solo puede mover su propia sesión; si conduce mueve su vehículo
también. No hay físicas de colisión. ENTER exige proximidad
<=5 unidades y dimensión idéntica. Los scripts crean/destruyen entidades.

## Extensión 1.0.0-rc1

| Cliente | Respuesta |
| --- | --- |
| ME1 PROFILE token | ME1 PROFILE health armour skin angle money score color alive controllable weapon |
| ME1 DETAIL token id | ME1 DETAIL id health armour skin angle color alive weapon |
| ME1 LOADOUT token | ME1 LOADOUT count weapon:ammo ... |
| ME1 SELECT token weapon | ME1 OK o ME1 ERR WEAPON |
| ME1 ATTACK token target | ME1 OK o ME1 ERR ATTACK |
| ME1 SPAWN token | ME1 OK o ME1 ERR SPAWN |
| ME1 COMMAND token /texto | ME1 OK o ME1 ERR COMMAND |
| ME1 UI token cursor after | ME1 UI next latest seguido de filas |
| ME1 RESP token serial response [text] | ME1 OK o ME1 ERR DIALOG |

DETAIL solo para jugadores visibles por radio y dimensión; no expone economía
ajena. PROFILE y LOADOUT solo propios. ATTACK requiere combat=true y reglas
descritas en gameplay_api.md. SPAWN solo si muerto y controlable. No se aceptan
valores de salud, economía ni armamento arbitrarios del cliente.

UI: comienzo cursor=0, after=última secuencia de mensaje procesada (0 inicial).
Las filas siguientes pueden ser:

    D dialogId serial titleHex bodyHex
    D -
    H itemId x y textHex
    M sequence textHex

Textos codificados por bytes en hex, "-" representa vacío, UTF-8 recomendado.
D se emite únicamente en la página inicial; D - indica no hay diálogo.
H contiene un elemento por página, next=0 al final o ID+1 del primer elemento
aún no enviado. Reconstruir la lista de HUD en cada recorrido completo.
M contiene mensajes con secuencia mayor a after que caben en ese datagrama;
latest indica la última secuencia devuelta (o after si no hubo mensajes).
Procesar en orden creciente, evitar duplicados. Un cliente lento puede perder
mensajes del buffer; la consulta no es ACK ni entrega fiable.
RESP: serial del diálogo, response 0 (cancelar) o 1 (aceptar), texto ASCII
de hasta 120 bytes. El servidor valida y consume el serial antes del callback.


## Consultas legacy opt-in de jugadores
Además de i/r/p, `legacy_player_queries=true` habilita consultas binarias c/d
documentadas en https://open.mp/docs/tutorials/QueryMechanism. c retorna nombre
y score; d incluye ID y una estimación inicial de latencia tomada del tiempo
entre el envío del reto ME1 y la recepción de JOIN (no RTT actualizado).
Se limita la respuesta a 1200 bytes: las listas grandes pueden ser parciales;
el contador de filas describe solo los registros devueltos. Desactivadas por
defecto por privacidad y amplificación UDP. No incluyen dinero, coordenadas,
tokens ni direcciones IP. Sin clientes legacy conectados ni protocolo de juego.

## RC2 — interfaz de compatibilidad

Solicitudes autenticadas ME1 (se conservan las anteriores):

- `ME1 LDIALOG token offset`: devuelve
  `ME1 LDIALOG id serial style next titleHex button1Hex button2Hex bodyPartHex`.
  Offset=0 empieza; next=0 termina. Una página contiene hasta 350 bytes
  de cuerpo. Comparar serial en todas las páginas antes de ensamblarlas.
  `ME1 LDIALOG -` indica que no hay un diálogo de compatibilidad.
- `ME1 DRESP token serial accepted listitem [text]`: respuesta única
  validada. accepted = 0 o 1, listitem=-1 para no listas/cancelar.
  En estilo de lista con respuesta positiva se valida índice.
- `ME1 PTD token cursor`: primer cursor=0; devuelve
  `ME1 PTD next id x y letterX letterY textX textY color boxColor background font alignment outline shadow box proportional selectable textHex`.
  next=0 termina o próximo id+1; `ME1 PTD 0 -` si no hay elementos visibles.
  Los clientes reconstruyen la lista a partir de cero en cada ciclo.
- Filas M de UI: las de EngineMessage de RC1 no cambian; los mensajes
  SendClientMessage pueden incluir un entero de color después de textHex.

LDIALOG no es el D de EngineShowDialog (son dos interfaces, mutuamente
excluyentes) y PTD no es el H de EngineSetHUD. Son metadatos para clientes
propios; no RPC de SA-MP/open.mp. No hay garantías de entrega/orden en UDP.

## RC3 — entidades dinámicas
`ME1 DYNAMIC token cursor` (cursor inicial 0, máximo 1000000).
Respuesta ASCII de hasta 1200 bytes, formada por:
`ME1 DYNAMIC next | id kind model type color x y z rx ry rz drawDistance size priority textHex`
seguida de cero o más filas separadas por " | ". kind: 1 objeto, 2 pickup,
3 etiqueta, 4 checkpoint. Campos sin aplicación se mantienen en cero o
valores por defecto. textHex es "-" si vacío, de otro modo bytes hex.
next=0 si final; de lo contrario enviar exactamente ese cursor, exclusivo.
Reconstruir escena en cada recorrido; no es snapshot atómico ni replicación fiable.
Solo entidades visibles por radio, mundo, interior y destinatario.
`ME1 PICKUP token id`: intento de recoger, valida sesión, proximidad y cooldown;
`ME1 OK` o `ME1 ERR PICKUP`. No concede dinero/items por sí mismo.

## RC4: ME2 fiable (stop-and-wait)
ME1 se conserva. ME2 agrega una secuencia decimal 1..2147483647, empezando
en 1 para HELLO. Un solo comando pendiente por sesión.
Solicitud: ME2 1 HELLO Nombre
Respuesta: ME2 1 ME1 CHALLENGE <code>
Solicitud: ME2 2 JOIN <code>
Respuesta: ME2 2 ME1 WELCOME <id> <token>
Solicitud siguiente: ME2 3 PING <token>
Si se pierde la respuesta, retransmitir exactamente los mismos bytes y
secuencia. El servidor devuelve la última respuesta almacenada sin repetir
efectos. Cambiar la petición con la misma secuencia, saltar números o
retransmitir una petición anterior a la última devuelve ERR SEQUENCE.
Un token incorrecto no consume la secuencia. ME1 no puede ejecutar comandos
en una sesión ME2 activa. QUIT conserva su respuesta unos segundos.
El límite de respuesta global de UDP es 1232 bytes (ME1 conserva 1200).
Después de agotar reintentos el resultado es incierto: no asumir que un
comando mutador no se ejecutó. No garantiza entrega futura, persistencia
del historial tras reinicio, cifrado, protección contra MITM ni fiabilidad
RakNet. Es un protocolo propio de pruebas, no un protocolo SA-MP/open.mp.
El cliente Python acepta --reliable (ME1 por defecto).

## RC5: escena clásica y texto de bytes extendidos

CHECKPOINT token => ME1 CHECKPOINT x y z radius o ME1 CHECKPOINT -
MAPICON token cursor => ME1 MAPICON next slot x y z type color style
o ME1 MAPICON 0 -. Empezar cursor=0. next es slot+1 o 0 al terminar.
GTEXT token => ME1 GTEXT serial remainingMs style textHex o ME1 GTEXT -
Mantener el último serial para no reiniciar visualmente la expiración.
Las etiquetas y pickups estáticos se exportan vía DYNAMIC; al recoger
uno estático el servidor llama OnPlayerPickUpPickup en vez del callback dinámico.
SAYHEX token hex / COMMANDHEX token hex transportan hasta 120 bytes
(0x20..0x7e y 0x80..0xff); hexadecimal válido de longitud par, sin NUL.
COMMANDHEX debe comenzar con slash al decodificar. Estas dos peticiones
admiten hasta 320 bytes ME1; ME2 hasta 336 bytes incluyendo su prefijo.
La respuesta de ambos es ME1 OK o error. Los mismos comandos están
disponibles con ME2 y una secuencia delante.


## RC6: movilidad y metadatos
ENTER token vehicleId [seat] — por defecto 0 (conductor); 1..7 pasajeros
según capacidad configurada. Exige asiento libre, mismo mundo/interior,
proximidad y puerta no bloqueada. POS del pasajero se rechaza.
PLAYEREX token playerId => ME1 PLAYEREX playerId vehicleId seat action
o ME1 ERR NOT_VISIBLE. seat=-1 si no hay vehículo; action es metadata.
VEHICLE token vehicleId => ME1 VEHICLE vehicleId seatCount vx vy vz driverId
[passengerId ...] engine lights alarm doors bonnet boot objective plateHex
o ME1 ERR NOT_VISIBLE. Hay seatCount-1 passengerId, -1 significa vacío.
Flags -1/0/1; placa vacía "-"; velocidades lineales en unidades/segundo.
Los comandos requieren sesión y visibilidad por dimensión y distancia.
ME2 admite los mismos comandos mediante su prefijo secuencial.
No cambia el esquema de STATE, VIEW, PROFILE ni LOADOUT.

## RC7: respuestas de diálogo binarias codificadas

ME1 DRESPHEX token serial accepted listitem textHex => ME1 OK o ME1 ERR DIALOG/
BAD_PACKET/BAD_TEXT. El texto usa hexadecimal de hasta 120 bytes, o "-" para
vacío. Los bytes extendidos se preservan; no se aceptan NUL o caracteres de
control. Igual que DRESP, exige serial activo, respuesta 0/1, índice válido
según estilo y consume el diálogo una sola vez. Disponible en ME2; este
comando admite hasta 320 bytes ME1, 336 ME2.

## RC8 — escena coherente (SCENE)

ME1, o ME2 con secuencia y la misma semántica de retransmisión de RC4.
Autenticación por sesión, sin cambios a VIEW, DYNAMIC, VEHICLE o PLAYEREX.

    ME1 SCENE token 0 0
    ME1 SCENE token serial pageIndex
    ME1 SCENEEND token serial

El primer comando congela las filas de entidades visibles en una ejecución
del hilo propietario del mundo. serial es un entero decimal uint64 no nulo,
asignado por el servidor a la captura. pageIndex empieza en 0. Respuesta:

    ME1 SCENE serial pageIndex next world interior total count
    P id generation name x y z angle skin health armour color alive controllable weapon vehicleId seat specialAction
    V id model x y z angle color1 color2 health siren seatCount vx vy vz driver passenger1 passenger2 passenger3 passenger4 passenger5 passenger6 passenger7 engine lights alarm doors bonnet boot objective plateHex
    O id model x y z rx ry rz drawDistance
    D id kind model type color x y z rx ry rz drawDistance size priority legacy textHex

Cada fila ocupa un renglón y sus campos se separan por espacios ASCII;
la respuesta contiene count filas (1..16). total es el número completo
de filas, incluyendo el jugador local. next=0 indica última página; en
otro caso next=pageIndex+1. El cuerpo está limitado a 1050 bytes;
la respuesta ME1 completa no supera 1200 bytes. Los números flotantes
usan punto decimal y hasta nueve cifras significativas. Los enteros de
color son RGBA de 32 bits sin signo. Las posiciones usan unidades del
mundo; las velocidades, unidades del mundo por segundo, no km/h.
name se restringe al alfabeto de nombres ME1. El usuario conectado y
otros jugadores visibles se identifican por id y generation (uint64,
único por admisión de jugador durante la vida del proceso; no es token).
El array de siete pasajeros incluye -1 para asientos vacíos/no disponibles.
Los siete parámetros conservan sus significados RC6 y valores -1/0/1.
D usa los kind de RC3, legacy=1 para entidades clásicas en almacén dinámico,
no para el protocolo. textHex y plateHex son hex por byte sin transcodificar,
"-" indica vacío. Los clientes mantienen bytes y eligen codificación.

Filtros: jugadores, vehículos y objetos clásicos por mundo/interior y
radio 3D; objetos clásicos además por drawDistance cuando no es cero.
Dinámicos por los filtros del almacén DYNAMIC (streamDistance, destinatario,
mundo e interior; drawDistance se exporta como metadato para el cliente).
No se incluye dinero, munición, inventario privado, tokens o dirección IP.
El id de conductor/pasajero es visible porque ocupa un vehículo visible.
Otros campos de HUD y diálogos continúan en sus consultas particulares.

La captura pertenece al par id/generation del solicitante. Cambios en
entidades y desconexiones de terceros quedan reflejados en la siguiente
captura (las páginas anteriores permanecen inmutables). Si el solicitante
cambia de mundo/interior, incluso ida y vuelta, las nuevas consultas a
esa captura se rechazan. Los cambios de posición no invalidan una captura,
cuya visibilidad corresponde al instante inicial. Las capturas son volátiles,
no persisten al reiniciar. ME2 puede repetir su última respuesta ya expedida
sin volver a ejecutar SCENE o SCENEEND.

Límites de desarrollo: una captura por segundo por sesión (también cuentan
intentos fallidos de capacidad/tamaño); máximo 32 capturas activas, 1 MiB
de cuerpo serializado por captura (32 MiB de cuerpos retenidos más
estructuras y capacidad de asignación; una temporal al construir).
Caducidad fija de 30 segundos desde captura, no renovable por consultas;
liberar cuando termina con SCENEEND (ME1 OK). Una nueva captura válida
reemplaza la anterior de la misma sesión; el cierre de sesión y la
caducidad liberan automáticamente. Errores:
- ME1 ERR BAD_CURSOR: serial/pageIndex inválido o página inexistente.
- ME1 ERR SCENE_RATE: esperar al menos un segundo entre inicios.
- ME1 ERR SCENE_BUSY: no hay espacio de captura en el servidor.
- ME1 ERR SCENE_TOO_LARGE: no se puede capturar sin superar el límite.
- ME1 ERR SCENE_STALE: inexistente, vencida, liberada o no perteneciente a
  la sesión/dimensión actual.

El cliente verifica serial, pageIndex, total, dimension y ausencia de
IDs duplicados en todo el recorrido. Solo tras ensamblar todas las filas
y recibir SCENEEND OK sustituye su escena anterior. Para reconciliar
identidades usar (tipo, id, generation) en P y (tipo, id) en el resto.
Restablecer estado al reconectar o reiniciar servidor. Detectar añadidos,
eliminados y modificados; un jugador con el mismo id y nueva generación
es una eliminación seguida de una adición, nunca una actualización.
tools/scene_client.py implementa esta lógica; el comando interactivo
scene del cliente de diagnóstico permite probarla.

No hay replicación push, compresión, deltas de red, snapshots incrementales,
interpolación, físicas ni garantías de captura completa en escenarios de
alto tráfico (la caducidad, el límite de paquetes o de memoria pueden
interrumpir el recorrido). En RC8 el filtrado era un escaneo lineal. RC9 indexa entidades dinámicas;
los jugadores, vehículos y objetos clásicos aún se recorren linealmente.
Este cambio no implementa ni emula el protocolo de juego SA-MP/open.mp.

## RC9 — índice espacial dinámico

No se modifica el formato de ME1 DYNAMIC ni SCENE/SCENEEND. Se mantiene la
selección exacta por distancia 3D, dimensión y destinatario, y el orden
ascendente de IDs. DYNAMIC utiliza como cursor el último ID emitido;
puede cambiar su valor frente a RC8 cuando había IDs invisibles entre filas,
pero conserva la semántica de cursor exclusivo. SCENE congela las mismas
filas al capturar. El índice acelera la selección de candidatos, no altera
las garantías de entrega, visibilidad del cliente ni seguridad del transporte.

## RC10: diagnóstico de navegador
`python3 tools/legacy_browser.py --host 127.0.0.1 --port 7777` consulta i/r/p.
`--players` solicita d explícitamente. Solo consultar servidores autorizados.
El decodificador limita el cuerpo a 1200 bytes, valida longitudes y cabecera,
rechaza reglas duplicadas y verifica el eco de ping. Latin-1 conserva el valor
numérico de cada byte; no identifica automáticamente la página de códigos.
No es un cliente de juego ni implementa RCON. Referencia:
https://open.mp/docs/tutorials/QueryMechanism
