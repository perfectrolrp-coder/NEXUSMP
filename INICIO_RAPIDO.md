# Inicio rápido — NEXUS-MP RC28

Este paquete es una versión candidata de **desarrollo local**. No es un
reemplazo estable de samp-server/omp-server. La conexión desde clientes
SA-MP 0.3.7 / 0.3.DL y open.mp no está implementada.

## Linux x86-64

1. Descomprimir y abrir una terminal dentro de la carpeta.
2. Arrancar Pawn (gamemode demo compilada):

       chmod +x start-linux.sh release/linux-x86_64/engine-server release/linux-x86_64/pawncc
       ./start-linux.sh pawn

3. En otra terminal dentro de la misma carpeta:

       python3 tools/native_client.py --name DevTester --drive --interactive

4. Al entrar, ejecutar `command /help`, `profile`, `ui`, `resp 1 1 yes`,
   `view`, `quit`. En la consola del servidor: `status`, `entities`, `players`, `quit`.

Para ejecutar Lua: `./start-linux.sh lua`. Para Pawn y Lua simultáneos:
`./start-linux.sh dual`. Las demos usan SQLite local (data/demo.sqlite).
El modo `core` inicia sin gamemode.

Los binarios precompilados requieren Linux x86-64 y bibliotecas del sistema
compatibles; si no ejecutan, compilar con Make o CMake según README.

## RC4: MySQL y red fiable

- `./release/linux-x86_64/nexus-mp --config configs/server.cfg --check-config` valida configuración sin iniciar el motor.
- `python3 tools/native_client.py --name DevTester --reliable --interactive` utiliza ME2.
- MySQL/MariaDB opt-in: ver docs/mysql_api.md.

## RC3: streaming y sscanf
- `./start-linux.sh nexus`: demo compilada del SDK.
- En el cliente Python interactivo escribe `pos 0 0 0`, `dynamic`,
  `pos 5 0 0`, `pos 8 0 0`, `pickup 3` y `ui`.
- Para código Pawn nuevo: `#include <nexus>`.
- Los detalles y restricciones están en docs/nexus_compatibility.md.

## RC2: SDK y puente conservados

- `./start-linux.sh compat`: demo de las funciones estilo legacy, sin
  cliente GTA. En cliente interactivo escribe `ldialog`, `ptd` y
  `dresp 1 1 0 Information`. Consulta `ui` para ver los mensajes.
- `./start-linux.sh bridge`: motor en puerto 7788 para un host legacy
  separado. Instrucciones completas en bridge/README.md.
- Para adaptar una gamemode, consulta docs/compatibility_api.md y el
  análisis de PerfectRolRP en docs/perfectrolrp_audit.md.
  
## Windows x64

RC15 incluyó Nexus.exe x64 compilado de forma cruzada y probado en Windows Server 2022. RC28 incorpora cambios del motor: consulta el informe de pruebas de esta entrega. Para recompilar, preparar Visual Studio 2022 con
herramientas C/C++, CMake y Python 3. Abrir PowerShell desde la raíz y ejecutar:

    .\tools\build-windows.ps1

El script detecta Visual Studio, compila x64, ejecuta pruebas y verifica
que Nexus.exe arranque con un AMX recién compilado. Si termina correctamente,
genera release/NEXUS-MP-windows-x64.zip y copia los binarios a release/windows-x64.
No se ha ejecutado en Windows en esta revisión.

Iniciar con doble clic en start-windows.bat, o desde la raíz:

    .\release\windows-x64\Nexus.exe --config configs\pawn-portable.cfg

SQLite y Lua requieren DLL x64 compatibles y de confianza (no incluidas).
Para incorporarlas y probar las rutas correspondientes, usar los parámetros
-LuaDll y -SQLiteDll. Ver README.md.

## Revisar gamemodes existentes

La herramienta siguiente identifica nativas importadas por nombre sin
ejecutar la gamemode:

    python3 tools/audit_amx.py ruta/a/mi_gamemode.amx

Nativas ausentes requieren adaptación. Incluso si los nombres coinciden,
las firmas o semántica pueden ser distintas. PerfectRolRP y Vértice Roleplay
no fueron ejecutadas ni verificadas contra este motor.

## Seguridad

Las demos escuchan en 127.0.0.1:7777. No cambiar a una interfaz pública ni
abrir puertos de producción: no hay autenticación, cifrado, seguridad
completa, física, ni interoperabilidad de juego legacy. Ver README y docs.

## Capturas coherentes de escena (RC8)

Con el servidor local en marcha, ejecuta:

    python3 tools/native_client.py --reliable --interactive --name EscenaTester

En la consola del cliente, escribe `scene`. Repite después de un segundo
para ver entidades nuevas, retiradas y modificadas. El cliente de diagnóstico
no renderiza modelos ni conecta con clientes de juego.


## Prueba RC28 con SA-MP 0.3.7-R2

Cierra la instancia anterior, extrae RC28 en una carpeta nueva y ejecuta
`start-windows.bat`. Conecta a 127.0.0.1:7777 desde el cliente instalado.
En la consola busca las líneas [legacy]: cookie issued, cookie verified
y post-open datagram observed. Después busca Transport decoded, Client connection request identified y Reliable transport ACK prepared. Busca también Compatibility challenge queued, Client ACK confirmed server sequence=0, Compatibility proof verified y Client reported transport arrival. Si el cliente sigue reintentando, esas líneas
identifican hasta qué etapa llegó la negociación. No publiques capturas
de credenciales ni datagramas brutos. Si aparece RPC 25 validated; World player created, el motor admitió el ingreso de aplicación experimental y despachó Connect a los scripts activos. Con legacy_init=true también busca RPC 139 InitGame queued, RPC 139 InitGame transport ACK confirmed (o progress inferred from class request) y RPC 128 class preview queued. Con legacy_spawn=true, busca RPC 129 spawn decision queued: allowed y RPC 52 initial World spawn completed. Estos registros indican autorización y confirmación del primer spawn en el World del motor. RC23 fue confirmado gráficamente por el usuario. En RC24 el spawn de prueba y el valor por defecto son (1263.2261, -1563.6696, 13.6910), skin 188, ángulo 90. Los gamemodes propios pueden definir otro spawn.

Antes del spawn el plazo de progreso es de 10 segundos. Después se usa timeout_seconds (30 segundos en pawn-portable.cfg). Busca "Active on-foot session: packet 207 accepted": indica que la posición entrante actualiza el World; las tramas válidas y nuevas mantienen la conexión incluso sin desplazamiento. No hay sincronización saliente entre jugadores ni en vehículos. Mantén bind=127.0.0.1; no uses gamemodes ni bases de producción. Prueba caminar al menos 45 segundos y comparte el resultado de la consola.

### Chat de prueba RC28

Al completar el spawn, debe aparecer el mensaje de bienvenida de la demo. Pulsa T, escribe hola y envía. El motor anuncia RPC 101 chat dispatched. Debe aparecer tu nombre seguido del texto. Ejecuta /help, el motor registra RPC 50 command dispatched y la demo envía su respuesta. Dos clientes reciben el chat normal solo a 20 unidades o menos, en el mismo mundo e interior (configurable). RC28 aún no transmite avatares remotos al cliente legacy. El límite experimental es 120 bytes entrantes y ocho solicitudes de chat/comandos por segundo por sesión.

Los mensajes y comandos pasan por Pawn/Lua. Una devolución explícita 0/false de OnPlayerText evita el envío global; sin callback se permite. OnPlayerCommandText devuelve 0/false para no manejado; en Lua un callback presente sin retorno se considera manejado por compatibilidad con las demos. No se altera el transporte ME1.

## Cliente NL-MP 0.3.0

Consulta [el cliente propio](clients/nl-mp/README.md). Usa el mismo servidor, puerto y chat de proximidad.

Para la escena 3D original, ejecuta start-nlmp-windows.bat (en lugar de start-windows.bat) y conecta NL-MP. La demo usa los IDs de malla propios 60001 y 60002; no está destinada al cliente legacy. Los comandos RP reservados se pueden desactivar con rp_chat_commands=false.

## Prueba del entorno nativo RC28
Ejecuta `start-nlmp-windows.bat` y abre dos instancias de NL-MP 0.3.0 con nombres distintos. WASD y espacio, prueba caminar contra los prismas, subir a los bajos y conversar. La configuración de la física es independiente del modo legacy. No arrancar los dos perfiles en 7777 a la vez.
