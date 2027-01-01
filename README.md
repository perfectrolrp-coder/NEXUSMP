# NEXUS-MP — 1.0.0-rc28 (simulación nativa y NL-MP 0.3.0)

Nombre del proyecto: NEXUS-MP. Se conserva engine-server como alias técnico compatible.

Motor de servidor multijugador independiente en C++20/C, con adaptadores de
protocolos, scripting Lua y Pawn y SDK de plugins. No incluye recursos de GTA
ni código del servidor SA-MP/open.mp. El compilador y la VM Pawn 3.10.11 son
dependencias abiertas del repositorio openmultiplayer/compiler, identificadas
con sus avisos de licencia en third_party/pawn.

## Aviso de entrega

RC28 es una versión candidata de desarrollo local, **no** una versión 1.0 estable.
No se debe anunciar como servidor SA-MP/open.mp jugable ni exponer a Internet:
los transportes ME1/ME2 no tienen cifrado/autenticación de cuentas, anticheat completo o pruebas de producción. RC21 agrega la autorización RPC 129 y la confirmación RPC 52 tras InitGame y la previsualización RC20. La autorización respeta la clase seleccionada y los callbacks Pawn/Lua. RC22 admite solicitudes de clase con índice de 32 y 16 bits. La prueba aportada de RC22 en SA-MP 0.3.7-R2 confirmó RPC 128 y recibió RPC 129 de 32 bits sin aprobarlo. RC23 admite las dos formas exactas de RPC vacío (24/32 bits) para 129/52, preservando los controles de spawn. La prueba gráfica de RC23 aportada por el usuario confirmó el spawn, pero la sesión caducaba sin actividad reconocida. RC24 establece el spawn inicial por defecto y de las demos en (1263.2261, -1563.6696, 13.6910), skin 188 y ángulo 90. Acepta posición entrante del paquete 207 después del spawn; El registro real del usuario RC24 confirmó recepción del paquete 207 y aproximadamente 80 segundos de sesión. RC25 conecta RPC 101 (chat), RPC 50 (comando) y RPC 93 (mensaje de servidor) con Pawn/Lua. Las pruebas automatizadas RC25 usan pares sintéticos; la prueba gráfica del chat sigue pendiente.
La prioridad de una versión estable es la interoperabilidad real.

## RC28 y NL-MP 0.3.0

- Modo nativo opt-in: el cliente transmite intención de movimiento y salto; el servidor resuelve velocidad, gravedad, contacto con el suelo y colisiones.
- Snapshots MOTION con ID y generación; cliente con interpolación, no predicción, y retención de entrada de 420 ms como máximo sin nuevos paquetes.
- Colliders de modelos propios configurados con semiejes XY y altura, para objetos estáticos y dinámicos verticales y rotación Z. Los límites dinámicos de modelos se amplían a 65535 únicamente en modo de física.
- Demo independiente: `start-nlmp-windows.bat` y `NL-MP.exe`. La demo legacy sigue separada; no iniciar ambos servidores en el mismo puerto.
- [Detalles y alcance de RC28](docs/rc28-validation.md).

## RC27 y NL-MP 0.2.0

- Chat normal local: radio de 20 unidades (configurable de 1 a 200), distancia 3D, mismo mundo virtual e interior, atenuación por distancia y callback Pawn/Lua antes de enviar.
- `chat_auto_broadcast=false` conserva los callbacks y permite que un gamemode gestione su propio chat. `SendClientMessageToAll` sigue siendo explícitamente global.
- Canales RP reservados: /w y /susurrar (25% del radio normal, 5 unidades por defecto), /s y /gritar (250%, 50 por defecto), /me y /do (radio normal). Se aplica el veto OnPlayerText al cuerpo del mensaje. `rp_chat_commands=false` devuelve esos comandos al gamemode; desactivar chat automático también los desactiva.
- [NL-MP 0.2.0](clients/nl-mp/README.md): renderizado 3D experimental de entidades SCENE, geometría propia, cámara, mallas OBJ, corrección de cadencia y escena nativa de prueba. No requiere GTA.

## Estado real

| Componente | Estado |
| --- | --- |
| Núcleo, configuración, consola, UDP IPv4, sesiones | Implementado |
| Protocolo nativo ME1: conexión, posición, ping, texto, escena y vehículo | Prototipo funcional |
| Consultas SA-MP i/r/p; c/d opt-in | Implementadas a nivel de paquetes; sin launcher original verificado |
| Apertura UDP legacy de SA-MP 0.3.7 | Cookie + respuesta inicial; RC16 observada con cliente real, solo loopback |
| Transporte legacy | Experimental: tramas no fragmentadas, ACK, retransmisiones acotadas. Recepción RC17 confirmada por el usuario. |
| Comprobación de compatibilidad legacy | Experimental (RC18): desafío fresco, verificación de la respuesta y aceptación provisional del transporte; no identidad |
| Ingreso de aplicación legacy 0.3.7 (RPC 25) | Experimental RC19: versión 4057, nombre, token por endpoint, formato de serial, World y callback Pawn comprobados con peer sintético; solo loopback |
| InitGame / clase 0 (RPC 139/128) | Experimental RC20: bits exactos, entrega fiable ordenada y spawn leído del World; pruebas sintéticas con Pawn y Lua en Linux |
| Spawn inicial (RPC 129/52) | Experimental RC21: permiso tras clase válida, callbacks Pawn/Lua y transición World única, sin sincronización |
| Posición entrante a pie (207) | Experimental RC24: posición World y callback de movimiento; caducidad según timeout_seconds; sin replicación saliente ni anticheat |
| Chat y comandos legacy | Experimental RC25: recepción RPC 101/50, callbacks, veto de chat, salida RPC 93 fiable, chat por proximidad RC26 (nativo y legacy) entre sesiones con spawn; no avatares remotos |
| Conexión directa de juego SA-MP 0.3.7 / 0.3.DL y open.mp | RC23 confirmó spawn gráfico con 0.3.7-R2; pendientes replicación, vehículos, RPC de gameplay y autenticación de cuenta; 0.3.DL no admitido aún |
| Gateway opcional HTTP/ME2 con un host existente | Compilado; prueba extremo a extremo con host simulado, no host real |
| Subconjunto SDK estilo legacy, cadenas y TimerEx Pawn | Implementado y probado |
| PlayerTextDraws y diálogos legacy | Modelo y serialización ME1; sin interfaz gráfica |
| Lua 5.4: gamemode, eventos y timers | Implementado en Linux |
| Pawn/AMX 3.10.11: VM, nativas, callbacks, timers | Implementado y probado |
| Compilador pawncc 3.10.11 para celdas 32 bits | Incluido, probado en Linux x64 |
| Plugins propios | Experimental, ABI 1 |
| Vehículos, objetos, mundos virtuales e interiores | Implementado y probado |
| Streaming de escena por consulta (jugadores/vehículos/objetos/dinámicos) | SCENE inmutable + índice espacial dinámico para ME1/ME2 |
| Perfil, spawn, salud, armadura, economía y armas | Implementados (modelo abstracto) |
| Daño/respawn, diálogos y HUD | Implementados para ME1; sin renderer gráfico |
| SQLite persistente (clave/valor) | Implementado, opt-in |
| sscanf Pawn y Streamer Pawn/Lua | Subconjunto propio, implementado |
| MySQL R41 | Subconjunto Pawn (Connector/C); prueba de protocolo local |
| Pawn + Lua simultáneos | Opt-in (un runtime de cada tipo) |
| Pasajeros y velocidad cinemática | Implementados y probados por protocolo propio |
| Física de colisión, replicación push | Física elemental nativa opt-in; snapshots solicitados, no push; legacy sin cambios |
| Autenticación, cifrado, despliegue público | Pendiente |
| Linux | Make y CMake disponibles; consultar validación de RC28 |
| Windows | La receta PE32+ AMD64 con Zig y MSVC/CI están incluidas. RC28 se construye y verifica mediante CI; consultar el resultado de la revisión correspondiente. |

**No sustituye todavía a samp-server u omp-server.** Ejecuta AMX y Lua
escritos para su API propia, pero no proporciona las nativas completas de
SA-MP ni sus plugins; la conexión del cliente 0.3.7-R2 sigue siendo experimental y de alcance limitado. El cliente Python
es una herramienta de diagnóstico, no un cliente gráfico de GTA.

Para empezar, consulta **INICIO_RAPIDO.md**. La apertura experimental se documenta en **docs/legacy-opening.md**.

## Novedades RC9

- Índice espacial dinámico por bandas de radio, cuadrícula XY, mundo e interior.
  Acelera DYNAMIC, las filas dinámicas de SCENE y la búsqueda de checkpoints.
  Conserva el filtro exacto 3D y el orden de IDs. Los comodines no se replican.
- Mutación transaccional de posición, alcance y ámbito de entidades dinámicas:
  siete nativas propias compartidas por Pawn y Lua, 234 nombres Pawn en total
  (incluido runtime AMX). No son nativas nuevas de plugins externos.
- Consulta de jugador por ID directa; referencias estables al rehash y
  liberación de slots antes del callback de desconexión.
- Prueba diferencial contra búsquedas exhaustivas, incluyendo coordenadas
  negativas, cambio de banda, ámbito, tipo, eliminación y prioridad de CP.
  En una escena dispersa reproducible de 8192 entidades, 4 candidatas y
  1 visible; no implica una aceleración universal ni benchmark de latencia.
- Scripts, API, snapshots y recetas de compilación conservados; sin cambios
  al formato de datagramas ME1/ME2.

## Novedades RC8

- Protocolo SCENE/SCENEEND: instantánea coherente y paginada de jugadores,
  vehículos, objetos clásicos y dinámicos; captura en un único turno del núcleo.
- Posición, aspecto, acción, ocupación, salud, velocidad, parámetros y textos
  de entidades; nunca divulga token, inventario completo ni dinero de otros.
- Generación monotónica de jugador: un ID reutilizado no representa la misma
  entidad; invalidación al cambiar de dimensión y por caducidad.
- Límites: una captura por sesión y segundo, 32 capturas simultáneas,
  1 MiB de filas por captura, 30 s de vida. Error explícito al exceder límites.
- Cliente Python: comando interactivo `scene`, ensamblado estricto y
  diferencias añadido/eliminado/modificado; no aplica páginas parciales.
- Pruebas reales Pawn/Lua sobre ME1/ME2 y pruebas unitarias de límites,
  caducidad y aislamiento. Véase docs/native_protocol.md.
- Se conservan las 227 nativas Pawn, sin prometer nuevos protocolos legacy.

## Novedades RC7

- Gateway HTTP/ME2 opcional con diálogos y GameText del motor en el host
  autorizado, además de chat y comandos. Activación explícita en ambos extremos.
- Nuevo DRESPHEX: respuesta de diálogo con bytes extendidos intactos y
  serial validado; ensamblaje de hasta 1024 bytes de cuerpo de diálogo.
- Filtros de UI: no reenviar diálogos de contraseña, descartar diálogos
  demasiado grandes, rechazar IDs de otro host o generación/epoch anterior.
- Corrección de desplazamientos de bits de celdas AMX (incluidos colores
  de 32 bits), con rechazo controlado de conteos inválidos.
- GameText calcula tiempo restante sin arrastrar un timestamp antiguo.
- Receta Windows incluye las nuevas suites Pawn/bridge; sin EXE validado.
- Ver bridge/README.md para modo opt-in, requisitos del host y límites.

## Novedades RC6

- Vehículos con conductor y hasta siete pasajeros, asientos configurables
  (cuatro por defecto), bloqueo de puertas y liberación segura.
- Parámetros de vehículo y matrícula de hasta 32 bytes; estados accesibles
  desde Pawn, Lua y consultas de escena.
- Velocidad lineal con integración cinemática por tick, límites y propagación
  a todos los ocupantes; no es simulación física GTA.
- Inventario por 13 ranuras, GetPlayerWeaponData y acciones especiales como
  metadatos de jugador; 12 nombres nuevos (227 en total).
- Nuevos comandos UDP PLAYEREX y VEHICLE; ENTER admite asiento opcional
  sin cambiar el formato original de STATE/VIEW.
- Ver docs/mobility_api.md para diferencias y límites.

## Novedades RC5

- Ejecutable propio: `Nexus.exe` es el nombre de salida de CMake en Windows.
  El script prepara `release/windows-x64` y valida la configuración tras
  compilar con MSVC; RC15 incluyó el EXE obtenido mediante Zig y probado en Windows Server 2022.
  En Linux se conserva `nexus-mp`.
- Doce funciones Pawn/Lua para pickups estáticos, etiquetas 3D globales,
  checkpoints, iconos de mapa y GameText. Exportación por protocolo nativo;
  los clientes GTA aún no renderizan estos datos (ver docs/scene_api.md).
- Puente opcional: secuencias ME2 con retransmisión en la misma sesión
  y transporte de bytes extendidos y color de mensajes.
- Auditoría histórica de PerfectRolRP por nombres, no por imports AMX:
  143 símbolos reconocidos, 11929 referencias.

## Novedades RC4

- ME2: retransmisión con secuencia, supresión de duplicados y rechazo de
  comandos fuera de orden; conserva ME1.
- MySQL/MariaDB local: 36 nuevas nativas Pawn, consultas síncronas/asíncronas,
  caché, charset y escape; docs/mysql_api.md.
- Validación de configuración con --check-config. Red fuera de loopback
  bloqueada por defecto; habilitar solo en una red de desarrollo aislada.
- API Pawn preserva la codificación de entrada; las gamemodes fuente no
  se transmiten ni se recogen por el motor.

## Novedades RC3 (conservadas)

- SDK Pawn `<nexus>`, parser `sscanf` propio y transaccional (subconjunto).
- Streaming dinámico nativo, cuatro clases de entidades, filtros, IDs, callbacks,
  paginación y validación de pickups.
- Las 19 nuevas funciones de streaming están disponibles en Pawn y Lua.
- Demo `./start-linux.sh nexus`, cliente diagnóstico `dynamic` y `pickup ID`.
- Consulta las limitaciones y firmas en docs/nexus_compatibility.md.

RC4 agrega un subconjunto de MySQL; consultar docs/mysql_api.md para sus límites.

## Novedades RC2 (conservadas)

`./start-linux.sh compat` ejecuta una gamemode de ejemplo con el nuevo
`engine_compat.inc`, diálogos, mensajes, consultas y PlayerTextDraws.
El cliente de prueba interactivo acepta `ldialog`, `ptd` y `dresp`.
Para el puente opcional, ejecutar `./start-linux.sh bridge` (UDP 7788)
y leer bridge/README.md. Se requiere un host SA-MP/open.mp separado, no
incluido: este camino no es una conexión nativa de sus clientes.

La auditoría de la variante NORMAL del código aportado de PerfectRolRP
1.0.1 está en docs/perfectrolrp_audit.md, y las nuevas nativas en
docs/compatibility_api.md. No se han reemplazado sus plugins ni probado la GM.

## Inicio rápido en Linux x86-64

Desde la carpeta raíz extraída:

    chmod +x release/linux-x86_64/engine-server release/linux-x86_64/pawncc
    ./release/linux-x86_64/engine-server --config configs/pawn-demo.cfg

La gamemode demo.amx se distribuye ya compilada. Abre otra terminal y ejecuta:

    python3 tools/native_client.py --name Tester --drive

Verás en la consola main, callbacks, timers, texto y el cierre de la sesión.
El cliente consulta su posición y escena de entidades, intenta entrar al
vehículo de demostración, actualiza su posición y sale. Esta operación es
una simulación de estado por UDP, no una simulación gráfica o de física.

Para Lua, con la biblioteca 5.4 incluida:

    ./release/linux-x86_64/engine-server --config configs/lua-bundled-linux.cfg

Para iniciar solo el núcleo (sin scripting):

    ./release/linux-x86_64/engine-server --config configs/server.cfg

Configura una gamemode por defecto: pawn_script=gamemodes/demo.amx o
lua_script=gamemodes/demo.lua. Carga dual experimental:
    
    ./release/linux-x86_64/engine-server --config configs/dual-linux.cfg

El observador Lua y Pawn comparten el mundo y SQLite con timers separados.
Para usar el cliente de prueba interactivo:

    python3 tools/native_client.py --name Tester --interactive

Lee docs/gameplay_api.md para las nuevas funciones y sus límites.

## Compilar una gamemode Pawn

Desde la raíz, en Linux, usando el compilador incluido:

    ./release/linux-x86_64/pawncc gamemodes/demo.pwn -isdk/pawn/include -ithird_party/pawn/include -psdk/pawn/include/engine_prefix.inc -d1 -O2 -ogamemodes/demo.amx

Usa sdk/pawn/include/engine.inc y la API descrita en docs/pawn_api.md.
El motor rechaza nativas no implementadas. Soporta AMX 32 bits de celda,
8/8 (O0/O1) y 9/10 (O2 de 3.10.11), compacto y sin compactar. No se
requiere SA-MP instalado.

Revisar imports de una gamemode existente sin ejecutarla:

    python3 tools/audit_amx.py ruta/gamemode.amx

La auditoría compara nombres y formato, no garantiza firmas, comportamiento ni compatibilidad.

## Compilar el proyecto en Linux

GCC 14, Make:

    make -j4
    make test
    ./build/engine-server --config configs/pawn-demo.cfg

CMake (verificado con 3.31.6 y GCC 14):

    cmake -S . -B out -DCMAKE_BUILD_TYPE=Release
    cmake --build out -j4
    ctest --test-dir out --output-on-failure
    ./out/engine-server --config configs/pawn-demo.cfg

En Linux ambas opciones generan el ejecutable engine-server, el módulo sample-plugin,
el compilador pawncc y la gamemode de demostración. Los binarios de referencia
requieren bibliotecas de sistema compatibles; si no arrancan, recompilar.

## Compilar en Windows (ruta preparada, todavía no validada)

Se necesita Visual Studio 2022 con C/C++ de escritorio, Windows SDK, CMake y Python 3.
Desde PowerShell 5.1 o superior, en la raíz del proyecto:

    powershell -ExecutionPolicy Bypass -File .\tools\build-windows.ps1

El script detecta VS mediante vswhere y permite pasar -VisualStudioPath.
Compila en out-windows, prueba el motor y Pawn, verifica las cabeceras PE32+ AMD64
y ejecuta el servidor de demostración desde una carpeta temporal antes de generar:

    release/windows-x64/Nexus.exe
    release/windows-x64/pawncc.exe
    release/windows-x64/sample-plugin.dll
    release/NEXUS-MP-windows-x64.zip

El ZIP incluye solo gamemodes de demostración autorizadas, SDK, configuración,
licencias y un manifiesto de SHA-256 de cada archivo. NO se genera si la prueba
de ejecución o la integridad de ZIP falla. El runtime de MSVC se enlaza
estáticamente por defecto. Pawn no requiere una DLL AMX.

Para probar también Lua y almacenamiento SQLite, suministra DLL x64 de confianza
instaladas localmente:

    .\tools\build-windows.ps1 -LuaDll C:\libs\lua54.dll -SQLiteDll C:\libs\sqlite3.dll

La receta no descarga dependencias ni envía archivos privados. Sin esas DLL las
pruebas de Lua/SQLite no se ejecutan; la prueba de integración MySQL/MariaDB sigue
fuera de la receta Windows. En GitHub Actions, el workflow preparado ejecuta la
misma receta en Windows 2022 y publica el ZIP solo tras las pruebas. El repositorio
debe ser autorizado por el propietario. El flujo MSVC sigue sin validarse en esta ejecución. Véase la sección de compilación cruzada.

## Compilación cruzada Windows x64 (RC14)

Zig 0.15.2 genera ejecutables PE32+ AMD64 reales desde Linux, sin cambiar el motor:

    python tools/build-windows-zig.py --zig /ruta/a/zig --output out-cross-windows

Los binarios requieren el Universal CRT incluido en Windows modernos y las DLL de
sistema, no un compilador instalado. La compilación cruzada y las cabeceras PE se
comprobaron localmente; la ejecución de Windows debe verificarse por separado.
En RC15, GitHub Actions ejecutó 14/14 pruebas de integración en Windows Server 2022
y publicó el ZIP verificado. Los binarios de RC15 proceden exactamente de ese artefacto. Lua, SQLite y MariaDB siguen siendo opcionales y no
se incluyen DLL de esas bibliotecas con esta compilación cruzada.

## SQLite

Los ejemplos Linux con Pawn y Lua usan data/demo.sqlite y la biblioteca SQLite
incluida. El SDK expone almacenamiento clave/valor explícito. No se crean cuentas
ni se cargan datos de jugadores sin decisión de la gamemode. Ver gameplay_api.md.

## Configuración

Las configuraciones de ejemplo escuchan exclusivamente en 127.0.0.1:7777.
La consola admite help, status, players, entities, quit. Para uso sin consola:
--no-console. Prueba temporal: --duration 10. Otra configuración:
--config RUTA. Activar consultas legacy con legacy_queries=true. Las listas
de jugadores c/d son opt-in (legacy_player_queries=true), limitadas a 1200 bytes.

Para cargar nuestro plugin de ejemplo, añade la ruta apropiada a la
configuración (solo binarios confiables):

    plugin=./build/sample-plugin.so

Windows (después de compilar): plugin=./out/Release/sample-plugin.dll
Los plugins propios usan una ABI experimental, no compatible con plugins SA-MP.

## Mundo, dimensiones y streaming

- Capacidad de 512 vehículos y 4096 objetos activos con IDs monotónicos por
  tipo. La creación de entidades está reservada a código de gamemode.
- Mundos virtuales (0 a 1 000 000) e interiores (0 a 255) independientes:
  solo se muestran entidades de la misma dimensión del jugador y dentro
  del radio stream_distance (50 a 1500; 300 por defecto).
- ME1 VIEW devuelve jugadores remotos, vehículos y objetos en páginas
  acotadas a un datagrama. El cliente debe consultar periódicamente y
  reconciliar su escena. SCENE (RC8) es la alternativa consistente, incluye
  entidades dinámicas y el jugador local. No se envían actualizaciones automáticamente.
- ME1 ENTER/EXIT permiten ocupar/desocupar vehículos. Un único conductor,
  proximidad máxima de 5 unidades para entrada desde el cliente, sin física,
  con pasajeros y velocidad cinemática, sin procesamiento de colisiones o modelos visuales.
- Las nativas Pawn/Lua permiten crear, destruir, consultar posiciones,
  cambiar dimensiones y gestionar ocupantes. Consulta docs/entity_api.md.

## Límites y seguridad

- **Desarrollo local solamente.** No abrir al público. El transporte nativo
  ME1 no tiene entrega fiable, ME2 retransmite la última petición,
  y ninguno tiene cifrado ni autenticación de cuentas. Las consultas
  legacy pueden amplificar respuestas; mantener loopback o desactivarlas.
- La sesión queda vinculada a IP:puerto y token. Límites básicos de paquetes,
  1200 bytes de respuesta ME1 (1232 con ME2) y 256 jugadores máximos; no protección DDoS.
- Las posiciones se consultan mediante VIEW o SCENE (pull); no hay replicación push,
  interpolación, física ni sistema de colisiones. La visibilidad de jugadores, vehículos y objetos clásicos
  recorre colecciones acotadas; los dinámicos usan el índice espacial de RC9. VIEW no
  es una instantánea atómica. SCENE congela páginas durante la captura y
  requiere un nuevo recorrido periódico; puede rechazar escenas demasiado grandes.
- Lua 5.4: 16 MiB de memoria Lua y 100 000 instrucciones por llamada protegida.
- Pawn: validación preliminar de cabeceras, tablas y compactación, imagen
  máxima 16 MiB y cuota de 200 000 opcodes por ejecución. Un fallo detectado
  en callback deshabilita la gamemode y limpia timers. **No es sandbox**:
  nunca cargar AMX/scripts/plugins no confiables. La VM histórica no garantiza
  aislamiento frente a bytecode malicioso. La cuota no limita el tiempo
  consumido dentro de nativas C. No hay soporte de sleep/reanudación.
- El motor admite una VM Pawn y una Lua en modo dual opt-in, más un plugin propio.
- El nombre comercial y licencia de nuestro código se decidirán más adelante.
  Las dependencias Lua, Pawn y SQLite conservan sus propias licencias.

## Documentación
- docs/architecture.md: arquitectura
- docs/native_protocol.md: ME1
- docs/scripting_api.md: Lua
- docs/pawn_api.md: Pawn
- docs/compatibility_api.md: nuevo subconjunto legacy, cadenas y TimerEx
- docs/perfectrolrp_audit.md: análisis estático de migración
- bridge/README.md: gateway opcional
- docs/gameplay_api.md: jugadores, UI y SQLite
- docs/entity_api.md: vehículos, objetos, dimensiones y ocupación
- docs/validation.txt: pruebas y limitaciones
- docs/roadmap.md: siguientes pasos
- third_party/pawn/README.md: origen y modificaciones de Pawn
