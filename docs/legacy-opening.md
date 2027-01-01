# RC16 / RC17 / RC18 / RC19 / RC20: transporte UDP legacy experimental

La consulta del navegador y el intento de conexión del juego son rutas
distintas. El motor previo respondía a la primera. El adaptador independiente
de RC16 reconoce la solicitud UDP de apertura de la segunda.

La interfaz experimental usa el alfabeto fijo de bytes de la obfuscación legacy,
la máscara alternada del puerto de destino y su checksum. Referencia de
interoperabilidad: [openmultiplayer/RakNet, SAMPRakNet.cpp](https://github.com/openmultiplayer/RakNet/blob/master/SAMPRakNet.cpp)
y [identificadores de paquetes](https://github.com/openmultiplayer/RakNet/blob/master/Include/raknet/PacketEnumerations.h).
No se integra RakNet ni se importa su implementación de autenticación.
La cookie de apertura no es una credencial, ni cifra o autentica una sesión.

- Configuración explícita: legacy_handshake=true con bind=127.0.0.1.
- Entrada validada antes de asignar estado; máximo 128 endpoints pendientes.
- Cookie vinculada a IP y puerto del remitente; vence en 10 segundos.
- Respuesta de apertura solo tras verificar la cookie. Reintento idempotente.
- Consulta i/r/p y protocolo nativo siguen disponibles.
- No crea un jugador ni llama OnPlayerConnect. Registra una sola observación
  de datos posteriores por apertura verificada, sin volcar payloads crudos.
- Prueba de integración UDP: tests/legacy_handshake_integration.py.
  Simula datagramas a nivel de red, no ejecuta el cliente gráfico real.

RC17 incorpora el subconjunto descrito abajo. Pendiente: retransmisión de salida, autenticación, RPC, inicialización,
selección de clase, spawn y sincronización. Los clientes de juego pueden seguir
mostrando timeout. El modo es local y no es apto para despliegue público.

## RC17

La captura del usuario en RC16 confirma los tres indicadores de apertura:
cookie emitida, cookie verificada y un datagrama descifrado de 5 bytes.
El contenido exacto no fue capturado ni inferido como hecho a partir de su tamaño.

El lector NEXUS-MP implementa las reglas de formato de recepción de RakNet
legacy (referencia independiente pública: [ReliabilityLayer.cpp](https://github.com/openmultiplayer/RakNet/blob/master/Source/ReliabilityLayer.cpp),
[PacketPriority.h](https://github.com/openmultiplayer/RakNet/blob/master/Include/raknet/PacketPriority.h)
y [DS_RangeList.h](https://github.com/openmultiplayer/RakNet/blob/master/Include/raknet/DS_RangeList.h)).
No integra el código de esas implementaciones. Solo interpreta la interfaz
de paquetes no fragmentados y emite una confirmación ACK de transporte,
sin autenticar ni despachar el contenido.

- Máximo 32 tramas, 32 rangos ACK y 1024 números en el conjunto de rangos entrantes.
- Validación integral antes de cualquier ACK, con rechazo de tramas partidas,
  tipos no reconocidos, longitudes inválidas, rangos invertidos y colas truncadas.
- ACK solo para tipos de fiabilidad 8, 9 y 10; ordena y deduplica IDs.
  Un reintento recibe el mismo ACK. Los ACK entrantes no reciben un ACK.
- Se reconoce el tipo de solicitud de conexión 0x0b, sin ejecutar su payload.
- No se almacena el payload, no se loguean datagramas crudos.
- No se mantiene aún una cola de envío fiable, ni hay autenticación de sesión.
- La configuración sigue siendo local, experimental y no apta para exposición pública.
- Las pruebas verifican vectores en ambos sentidos y múltiples casos de rechazo.

## RC18: comprobación del protocolo y aceptación provisional

El cliente real del usuario produjo en RC17 los indicadores de decodificación
esperados: una trama fiable (tipo 8), secuencia 0, ocho bits de carga útil y
solicitud de conexión identificada. La recepción del ACK por el cliente
no estaba todavía confirmada por ese registro.

RC18 añade una cola saliente de un mensaje fiable por endpoint. Consume ACK
entrantes con rango/ID validado; retransmite la misma trama como máximo cuatro
intentos de envío con espera exponencial y abandona el intento vencido. Los
ACK no equivalen a admisión de aplicación. Los estados expiran y los recursos
siguen acotados a 128 endpoints. Solo se activa con legacy_handshake=true y
legacy_auth=true, y se rechaza cualquier bind no loopback.

Una solicitud válida inicia un desafío nuevo de 16 caracteres hexadecimales.
El verificador independiente calcula la compatibilidad con la interfaz pública
del protocolo (referencia [openmultiplayer/RakNet, SAMPRakNet.cpp](https://github.com/openmultiplayer/RakNet/blob/master/SAMPRakNet.cpp)
y [RakPeer.cpp](https://github.com/openmultiplayer/RakNet/blob/master/Source/RakPeer.cpp)).
La transformación agregada de formato se contrastó con 256 vectores públicos
sin incorporar su tabla ni implementación. SHA-1 se utiliza exclusivamente
porque es parte del formato legacy; no se considera seguridad moderna,
identidad del jugador, autenticación de cuenta ni protección antitrampas.

El servidor rechaza respuestas de longitud incorrecta y pruebas que no coinciden
con el desafío de ese endpoint. Tras verificarla, emite el mensaje de aceptación
de transporte, con dirección observada, índice provisional y token fresco.
No se admite una sesión de juego, no se aumenta el contador de jugadores,
no se llama OnPlayerConnect y no se despacha ningún RPC.
La prueba de laboratorio usa un peer sintético y comprueba la aceptación,
retransmisiones, ACK, rechazo de replay de otro endpoint e aislamiento.
La prueba del cliente gráfico real de RC18 está pendiente.


## RC19: RPC de ingreso de aplicación

La interfaz pública [PlayerConnect RPC 25](https://github.com/openmultiplayer/open.mp/blob/master/Shared/NetCode/core.hpp)
y [envelope RPC numérico](https://github.com/openmultiplayer/RakNet/blob/master/Source/RakPeer.cpp)
define los campos de interoperabilidad. NEXUS-MP usa su lector independiente,
con un límite de 1200 bits para este RPC; no vincula ninguna implementación
externa. Se exige longitud exacta y fiabilidad, versión 4057, nombre válido,
token de transporte XOR versión, serial hexadecimal con divisibilidad por
1001, versión textual imprimible y, opcionalmente, una extensión uint32.
El serial no se conserva ni registra y su formato no demuestra identidad.

La opción legacy_join=true requiere legacy_auth=true y legacy_handshake=true.
Está habilitada solo en la configuración Pawn portátil de laboratorio; no
permite un bind público, MySQL o storage_path. El modo crea un jugador World
cuando tiene tanto la llegada de transporte como el RPC válido, acepta su
reordenamiento, emite Connect a los scripts vigentes y evita duplicados.
El jugador no recibe un token de la interfaz nativa. No se realiza
inicialización del cliente, no se envían eventos de juego ni se aceptan
RPC adicionales. La sesión diagnóstica vence en diez segundos o se libera
al recibir desconexión. La generación del jugador impide borrar una sesión
nativa posterior por accidente.

Prueba propia tests/legacy_join_integration.py: peer sintético, rechazo de
versión DL, longitud, serial, token, nombres y capacidad, coexistencia nativa,
callback Pawn, desconexión, vencimiento y aislamiento del token nativo.
La interoperabilidad con el cliente real sigue pendiente. Siguiente etapa:
serialización de InitGame, clases y spawn, seguida de sincronización.

## RC20: InitGame y previsualización de una clase

Implementación propia del formato público de [RPC 139 PlayerInit](https://github.com/openmultiplayer/open.mp/blob/master/Shared/NetCode/core.hpp)
y [RPC 128 PlayerRequestClass](https://github.com/openmultiplayer/open.mp/blob/master/Shared/NetCode/class.hpp),
del envelope RPC numérico y de la fiabilidad ordenada legacy. Los valores
de política de juego son propios de NEXUS-MP: doce horas, clima cero,
gravedad 0.008, marcadores y lag compensation deshabilitados y periodo
de envío inicial derivado del tick_rate. El nombre de host se limita a
63 bytes, sin recodificar. Se informan 212 indicadores de presencia de
modelos 400..611 en World; no se envían objetos ni vehículos al cliente.

El mecanismo se activa con legacy_init=true (requiere legacy_join=true)
en la configuración Pawn portátil; conserva todas las restricciones RC19.
Al admitir RPC 25, se envía InitGame con el ID World asignado y una única
clase diagnóstica. El nuevo escritor conserva longitudes no alineadas,
usa fiabilidad ordenada 9, canal RPC 2 e índice de orden por endpoint,
sin modificar el escritor de apertura. Los ACK cancelan únicamente el
mensaje pendiente transmitido y las retransmisiones conservan los bytes.
Una solicitud de clase válida después del envío permite inferir progreso
si el ACK de InitGame se perdió (se registra como inferencia, no ACK).
La clase 0 usa posición, skin y ángulo de spawn definidos por el script
OnPlayerConnect. Se rechazan índices no admitidos y modelos incompatibles
con el rango legacy. Se suprimen solicitudes fiables repetidas; se conserva
como máximo una solicitud de clase diferida y 32 secuencias de clase.
No autoriza spawn, no concede armas ni replica estado. El jugador permanece
provisional: diez segundos sin progreso o agotamiento de retransmisiones
liberan su generación World, y también se admite desconexión.

La prueba tests/legacy_init_integration.py usa un decoder independiente para
validar todos los campos y los bits exactos, dos endpoints, orden, retransmisión,
ACK explícito y perdido, solicitudes malformadas, duplicadas y diferidas,
denegación de clase, vencimiento y callback Pawn/Lua (Lua requiere biblioteca).
No equivale a una prueba del cliente gráfico real. Siguiente etapa:
autorización de spawn, callback de spawn y sincronización mínima, tras validar
la interoperabilidad real de InitGame/clase.


## RC21: autorización y confirmación del primer spawn

Usa la interfaz pública de [PlayerRequestSpawn / PlayerRequestSpawnResponse RPC 129](https://github.com/openmultiplayer/open.mp/blob/master/Shared/NetCode/class.hpp)
y [PlayerSpawn RPC 52](https://github.com/openmultiplayer/open.mp/blob/master/Shared/NetCode/core.hpp).
El formato se implementa de forma independiente: el request 129 y la
confirmación 52 son RPC fiables con payload vacío exacto. La decisión 129
contiene un uint32 little-endian: 0 deniega, 1 autoriza.

- Opción `legacy_spawn=true` (por defecto false), depende de `legacy_init=true`.
  La configuración Pawn portátil de laboratorio la activa. Sigue limitada a
  127.0.0.1, sin MySQL ni almacenamiento persistente.
- Una selección de clase 0 debe haber sido enviada y coincidir con los datos
  World de spawn. Una solicitud prematura no puede autorizar el spawn.
  Una clase en cola o un frame todavía no enviado no se da por recibido.
- Se ejecuta `OnPlayerRequestSpawn(playerid)` si existe. Pawn: entero distinto
  de cero permite, cero deniega. Lua: booleano true o entero distinto de cero
  permite; false, nil u otro tipo deniega. Callback ausente permite; callback
  con error o runtime desactivado deniega. En dual scripting ambas decisiones
  deben permitir. Para Pawn, si el include existente no declara el callback,
  el script de prueba puede declararlo con `forward OnPlayerRequestSpawn(playerid);`.
  No se modifica ningún archivo Pawn ni include existente.
- Si el script altera skin/posición/ángulo de spawn al autorizar, se deniega
  hasta seleccionar la nueva clase; si cambia tras autorizar, se descarta la
  sesión provisional en vez de materializar una posición distinta.
- RPC 52 solo aplica tras un permiso 129 ya enviado. Restablece el estado del
  jugador con la rutina World y ejecuta OnPlayerSpawn una vez. Se conserva
  la generación del jugador y el aislamiento del token nativo.
- La cola de un envío y el ledger de hasta 64 secuencias impiden aplicar
  nuevamente RPC fiables; un ACK perdido se puede inferir por progreso de
  aplicación solo tras enviar el frame previo. No se deduce conexión real.
- La vida de la sesión todavía es de 10 segundos sin progreso. Se mantiene
  la limpieza al perder entregas. No hay respawn, datos de posición desde
  el cliente, replicación de entidades, cámara, diálogos, chat ni gameplay
  legacy. La siguiente etapa debe contrastar el cliente real y añadir
  sincronización mínima acotada mediante protocolos públicos.

Prueba: `tests/legacy_spawn_integration.py` en Linux y en la matriz Windows
Pawn-only. Emplea peers sintéticos y fixtures temporales originales. Ningún
archivo de gamemode privado es necesario.

## RC22: solicitud de clase del cliente real

La prueba aportada por el usuario con RC21 en SA-MP 0.3.7-R2 confirmó RPC 25 e InitGame (pantalla de selección), pero no hubo RPC 128 aceptado ni spawn. El adaptador exigía exactamente 16 bits para el índice de clase. La referencia de eventos del cliente SA-MP usa un entero de 32 bits; la interfaz pública de open.mp usa 16. El adaptador acepta ambas longitudes exactas y mantiene el índice completo (solo la clase cero es válida).

Referencias de interfaz: [eventos SA-MP](https://github.com/eweest/lua-samp/blob/main/moonloader/lib/samp/events.lua) y [NetCode class.hpp de open.mp](https://github.com/openmultiplayer/open.mp/blob/master/Shared/NetCode/class.hpp). No se copió código de estas referencias.

Se registran hasta 16 RPC posteriores a Join por sesión, únicamente sus metadatos (ID, cantidad de bits total y fiabilidad). Una caducidad registra su fase. No cambia la sesión provisional de 10 segundos ni se acepta sincronización de movimiento.

## RC23: forma vacía de RPC 129/52

La consola aportada de RC22 en SA-MP 0.3.7-R2 confirmó RPC 128 (60 bits de trama, índice 0) y posteriormente RPC 129 de 32 bits (reliability 8), sin decisión ni spawn. La implementación de referencia [RakNet, RakPeer.cpp](https://github.com/openmultiplayer/RakNet/blob/master/Source/RakPeer.cpp) muestra que los envíos RPC sin carga pueden incluir una segunda longitud comprimida de cero. La implementación propia del adaptador acepta exactamente las dos formas: 24 bits (cabecera + longitud cero) y 32 bits (longitud cero + marcador cero); no interpreta datos sobrantes como una solicitud válida.

La autorización y confirmación conservan clase, World generation, secuencia fiable, veto Pawn/Lua e idempotencia. El diagnóstico registra rechazos de RPC 129/52 sin copiar cargas útiles. No cambia la caducidad provisional ni se incorpora sincronización de movimiento.

## RC24: posición entrante después del spawn

Referencia de interfaz pública: [Pawn.RakNet OnFootSync](https://github.com/katursis/Pawn.RakNet/wiki/OnFootSync). Implementación independiente: paquete 207 cliente-servidor, 69 bytes incluyendo identificador. Solo se utiliza la posición, con validaciones de longitud, vectores, cuaternión y estado, sin aplicar vida ni armas. Se requiere sesión y spawn autorizado, generación vigente, jugador vivo y a pie. La secuencia de 16 bits impide aceptar duplicados/reordenados dentro de la ventana modular. Una actualización válida renueva timeout_seconds incluso si el jugador no se mueve; no se notifica posición repetida. No se replica a otros clientes.

RC23 fue probado gráficamente por el usuario. RC24 fija el spawn de demo y por defecto en 1263.2261, -1563.6696, 13.6910; skin 188; ángulo 90. Los gamemodes pueden cambiarlo. Validación gráfica RC24 pendiente.

## RC25: texto y comandos

Interfaz pública de referencia: [lista de RPC SA-MP](https://github.com/brunoo16/samp-packet-list/wiki/rpc-list), RPC 101 (cadena precedida por uint8), 50 (cadena precedida por uint32) y 93 (color RGBA uint32, longitud uint32, bytes). NEXUS implementa independientemente la lectura acotada de estos campos, entrega de callbacks Pawn/Lua, veto de texto, protección de repetición de 256 secuencias durante la sesión y salida fiable ordenada de la cola World. La recepción requiere spawn autorizado. El chat global se representa mediante RPC 93 con el nombre del emisor y no necesita avatares remotos. No se implementa todavía sincronización de otros jugadores ni diálogos legacy. Solo loopback.

## RC26: chat por proximidad

El chat normal de ambas familias de transporte usa el mismo filtro World: radio configurable (20 unidades), distancia 3D, mismo mundo virtual e interior, atenuación de color. El callback Pawn/Lua puede vetar difusión; `chat_auto_broadcast=false` permite reemplazarla desde el gamemode. `SendClientMessageToAll` no se vuelve local. La replicación gráfica legacy continúa pendiente.

## RC27: modos de rol

Los comandos reservados /w, /susurrar, /s, /gritar, /me y /do usan la misma distribución local que NL-MP. OnPlayerText recibe el cuerpo sin prefijo y puede vetarlo. Conserva OnPlayerCommandText para otros comandos; configura rp_chat_commands=false o chat_auto_broadcast=false para que el gamemode gestione todos sus comandos. No se incorpora replicación saliente de modelos/avatares legacy.
