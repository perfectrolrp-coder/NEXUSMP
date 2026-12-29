# Gateway legacy experimental (opcional)

No es una implementación RakNet ni un reemplazo de samp-server/omp-server.
Para una transición de desarrollo, un servidor SA-MP u open.mp existente
atiende a sus propios clientes y carga el filterscript engine_gateway.amx.
Un proceso Python local enlaza sus eventos con sesiones independientes ME2
en nuestro motor. No se incluye ni modifica el servidor legacy.

     Cliente legacy -> servidor SA-MP / open.mp -> filterscript Pawn
                               HTTP local autenticado |
                                     Gateway Python
                                            | UDP ME2
                                   Motor propio (Pawn/Lua)

El servidor legacy conserva sus físicas, gamemode y representación visual.
El motor propio recibe conexión, desconexión, posición, texto y comandos,
y puede devolver mensajes de chat con bytes extendidos y color. RC7 permite
además diálogos y GameText mediante el modo UI explícito descrito abajo.
No se migran automáticamente entidades, dimensiones, salud, spawn,
vehículos, HUD/PlayerTextDraw ni modelos a un cliente real. Los IDs legacy y NEXUS-MP son distintos.
Es un modo observador/integración, no un proxy de red transparente.

## Iniciar en Linux (mismo equipo; red local de pruebas)

1. Iniciar el motor en puerto UDP 7788, distinto del puerto típico del host:

       ./start-linux.sh bridge

2. Generar una clave nueva y compilar el filterscript con el compilador incluido:

       python3 bridge/prepare_gateway.py --output private-bridge --port 8765

   No compartir gateway_config.inc, bridge.key ni engine_gateway.amx:
   la clave está incorporada en el AMX. El directorio de salida debe estar vacío.
   En Windows, después de compilar el proyecto, usar
   --pawncc out/Release/pawncc.exe y arrancar el ejecutable con
   --config configs/bridge-demo.cfg. Windows no ha sido probado.

3. Arrancar el gateway en 127.0.0.1:8765:

       python3 bridge/gateway.py --key-file private-bridge/bridge.key --engine-port 7788

4. En la instalación de pruebas del servidor legacy, copiar solo el AMX
   privado a filterscripts/engine_gateway.amx. Agregarlo a la lista existente
   de filterscripts de server.cfg (SA-MP) o pawn.side_scripts de config.json
   (open.mp, ruta filterscripts/engine_gateway sin extensión).
   No reemplazar otras entradas existentes. Reiniciar el host.

5. Conectar un cliente real al servidor legacy de pruebas. Revisar la consola
   del motor. Reiniciar gateway y host juntos si cambia la instancia de host.
   La demo de compatibilidad recibe /info, chat y devuelve mensajes.

Referencias de especificación pública:
- https://open.mp/docs/scripting/functions/HTTP
- https://open.mp/docs/scripting/callbacks/OnPlayerCommandText
- https://open.mp/docs/server/ControllingServer
- https://open.mp/docs/server/server.cfg

## Contrato y límites

POST /event acepta un cuerpo application/x-www-form-urlencoded; clave de 256
bits generada localmente, boot de host, slot, generación y secuencia crecientes.
sync lleva nickname hexadecimal y coordenadas; chat/command texto hexadecimal;
leave cierra esa generación. El gateway usa un socket UDP exclusivo por sesión
y la autenticación de reto/token ME2. Respuestas incluyen generación, secuencia,
id del motor y hasta un mensaje hexadecimal con color; la siguiente consulta confirma haberlo
mostrado. Las secuencias protegen ante eventos atrasados y duplicados dentro de
una instancia. El host decide los nombres e identidad; no es autenticación
de cuentas. Se acepta ASCII alfanumérico/underscore de 3 a 24 caracteres
para los nombres, y bytes imprimibles incluidos los extendidos en el texto.
Los mensajes de retorno llevan su color de 32 bits (blanco por defecto). Si un nombre cambia,
la sesión ME1 se renueva. Un host nuevo requiere reiniciar el gateway.

Límite: 24 sesiones activas de prueba; no destinado a un servidor público.
El filterscript sincroniza hasta una sesión cada 100 ms y no bloquea el chat
ni los comandos originales. Se usa HTTP sin TLS en loopback, no en Internet.
El cap y el timeout pueden rechazar o perder eventos. No se filtran datos de
un host externo: iniciar ambos servicios en el mismo equipo. El gateway debe
estar cerrado al público, y el AMX generado es privado.

## Validación real

Se compiló el filterscript como AMX Pawn 8/8, y se ejecutó una prueba
HTTP contra el motor real usando un host Python simulado. Se verificaron
conexión, posición, chat, comandos, entrega de mensajes, salida y rechazo de
repeticiones/generaciones antiguas. NO se ejecutó el AMX bajo un servidor
SA-MP/open.mp real y NO se conectó un cliente GTA. Por tanto la ruta host real
está preparada pero no confirmada.

RC5 retransmite una solicitud ME2 hasta tres veces con la misma secuencia.
Si no recibe respuesta válida, cierra la sesión UDP; no reenvía mutaciones
en una nueva sesión (el resultado puede ser incierto). La siguiente sync
puede volver a intentar conexión una vez liberado el nombre por el motor.
SAYHEX/COMMANDHEX llevan hasta 120 bytes sin recodificarlos; no convierten
entre UTF-8 y páginas de códigos. No se admiten bytes de control ni NUL.


## RC7: modo UI opcional y explícito

Por defecto no se controla ningún diálogo o GameText del host. Para una
instalación dedicada de pruebas bajo tu control, habilitar ambos extremos:

    python3 bridge/prepare_gateway.py --output private-ui --port 8765 --ui
    python3 bridge/gateway.py --key-file private-ui/bridge.key --engine-port 7788 --ui

Cargar el AMX generado en el host como con el modo normal. El host debe
reservar todo el rango de diálogos 30000..32767 exclusivamente al puente y
no mostrar diálogos simultáneamente a los jugadores enlazados. También
debe permitir que sus GameText convivan con los del motor. El cierre del
diálogo bridge puede cerrar el diálogo actual del host; no activar si hay
otra interfaz que compite por él. No hay control de requerimientos gráficos
por cliente SA-MP versus open.mp. Los operadores deben informar a los
jugadores de que el host retransmite los eventos de juego al motor local.

El host pide ui=1 en sync; el gateway exige --ui. Respuesta OKUI:
    OKUI gen seq engineId epoch messageSeq messageHex colorHex dialogSerial dialogId style titleHex b1Hex b2Hex bodyHex gameTextSerial ms style textHex

Cero indica sin diálogo/GameText, "-" cadena vacía. El gateway reúne páginas
LDIALOG del mismo serial de forma acotada; al cambiar de sesión aumenta epoch.
El filterscript comprueba generación, secuencia y epoch, presenta el diálogo
con un ID reservado que no reutiliza durante la vida del slot/filterscript,
y solo remite sus propias respuestas. La API original de dialogId se mantiene
en la gamemode NEXUS. Se excluye explícitamente DIALOG_STYLE_PASSWORD (3).
Cuerpo máximo 1024 bytes; más grande se omite, no se trunca. Los estilos 0,
1, 2, 4 y 5 se representan; encabezado 64, botones 32, entrada 120 bytes.
GameText muestra una vez por serial y epoch, con duración restante.
Al final del rango de IDs (2768 por slot) el puente no reutiliza IDs: deja
de mostrar nuevos diálogos hasta reiniciar el filterscript. No se reenvían
diálogos de otros plugins o del gamemode original. No se entregan fuentes
Pawn, credenciales ni se registran cargas de texto.
Mientras espera confirmación de una respuesta se pausa el reenvío de chat
y comandos del slot hasta 3 segundos (el host original sigue funcionando).
Un resultado HTTP perdido puede dejar el evento incierto; no se repite
automáticamente una mutación en una nueva sesión.

Validación: compilación de ambos filterscripts; gateway local HTTP + UDP
con gamemode real Pawn y Lua; respuesta de 120 bytes e9...f1 intacta,
cuerpo paginado, cierre, cancelación, rechazo de password/oversize y
generación/epoch/serial antiguos. El propio receptor Pawn se ejecutó dentro
de NEXUS con HTTP simulado para validar ID reservado, parseo y callbacks.
Esto NO equivale a ejecutar el AMX con un host SA-MP/open.mp real.
