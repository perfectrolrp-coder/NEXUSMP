# Cambios

## 1.0.0-rc28 — movimiento nativo y NL-MP 0.3.0

- Movimiento autoritativo opt-in con velocidad normalizada, salto, gravedad, suelo plano, colisión contra prismas registrados y timeout de intención.
- Snapshot MOTION autenticado por el token de sesión, dimensión y generación de jugador; interpolación y entrada sostenida en NL-MP.
- Modelos dinámicos propios hasta 65535 en modo nativo de física; alcance por mundo/interior/jugador.
- Contraprueba de teletransporte POS/ENTER y pruebas UDP con dos sesiones; separación respecto de legacy.

## 1.0.0-rc27 — canales RP y NL-MP 0.2.0

- /w, /susurrar, /s, /gritar, /me y /do, con alcance relativo configurable, misma dimensión, moderación Pawn/Lua y atenuación de color. Opt-out para gamemodes propios.
- SCENE excluye jugadores legacy todavía no spawneados.
- NL-MP: renderer 3D software, cámara orbital, carga OBJ local por ID, mallas originales, representaciones abstractas de otros jugadores y vehículos, escena Pawn de prueba independiente.
- Cadencia de capturas corregida: no reinicia sesión ante SCENE_RATE, actualización cada 1.15 s.

## 1.0.0-rc26 — chat RP por proximidad / NL-MP 0.1.0

- Chat normal de cliente nativo y legacy mediante una regla compartida de distancia 3D, dimensión, spawn legacy y color atenuado.
- Radio configurable (20 por defecto); opción de desactivar difusión automática sin perder callbacks del gamemode y mensajes explícitos.
- Cliente NL-MP independiente en `clients/nl-mp`: transporte ME2, escena inmutable, navegación de diagnóstico 2D, texto/commands y paquete Windows separado.
- Prueba de interoperabilidad nativo/legacy, aislamiento de dimensiones, límites de distancia y veto Pawn.

## 1.0.0-rc25 — chat legacy y comandos

- La prueba real de RC24 confirmó spawn y posición, pero no chat.
- RPC 101 y 50: recepción acotada con bytes extendidos, acceso solo tras spawn, ventana antirrepetición y límite de ocho solicitudes por segundo por sesión.
- OnPlayerText y OnPlayerCommandText Pawn/Lua: retorno 0/false veta chat o indica comando no manejado. Ambas VMs pueden votar si se usa dual scripting.
- RPC 93: entrega fiable ordenada de EngineMessage, SendClientMessage y SendClientMessageToAll desde la cola World, incluido el mensaje de bienvenida. Mensajes largos se dividen en segmentos de 144 bytes.
- Chat global con prefijo de nombre para jugadores legacy ya spawneados, sin requerir replicación de avatares. Comando no manejado recibe respuesta. No modifica fuentes Pawn/.inc ni spawn.

## 1.0.0-rc24 — spawn fijo y actividad a pie experimental

- RC23 confirmó el spawn gráfico en SA-MP 0.3.7-R2; la sesión caducaba tras el spawn por falta de actividad reconocida.
- Spawn por defecto y demos Pawn/Lua: (1263.2261, -1563.6696, 13.6910), skin 188, ángulo 90 conservado en las demos. Los gamemodes pueden sobrescribir el valor.
- Tras el spawn autorizado, recibir posición del paquete 207 de longitud exacta y validar valores finitos/acotados y secuencia nueva. Actualizar World y OnPlayerPosition si cambia la posición. Actualización válida incluso en reposo renueva la sesión con timeout_seconds.
- No confiar en vida, armadura, armas ni otros estados del cliente. No hay replicación a otros jugadores, vehículos, combate legacy ni autenticación de cuentas. Solo loopback.

## 1.0.0-rc23 — RPC vacíos de spawn legacy

- RC22: prueba real SA-MP 0.3.7-R2 confirmó ingreso, InitGame y selección de clase RPC 128 en 32 bits de índice; RPC 129 llegó en tramas de 32 bits y no fue aceptado.
- RPC 129 y 52: admitir la segunda longitud comprimida cero de RakNet cuando la carga de aplicación está vacía. Se conservan las formas exactas de 24 y 32 bits; rechazar cargas no vacías, marcadores erróneos y datos sobrantes.
- Se conserva autorización, veto Pawn/Lua, deduplicación y caducidad provisional. Trazas acotadas para rechazos de RPC vacíos.
- Pruebas automatizadas incluyen forma de 32 bits, rechazo de valores no cero, longitud sobrante y repetición; el spawn gráfico debe ser comprobado en un cliente real.

## 1.0.0-rc22 — compatibilidad de la petición de clase SA-MP

- RPC 128: acepta el índice completo de 32 bits del cliente SA-MP y el formato de 16 bits de pares compatibles. Los índices fuera de rango no se truncan a clase 0.
- Diagnóstico acotado por sesión de metadatos RPC tras el ingreso, rechazo de RPC 128 y fase de caducidad. No se registran cargas útiles ni credenciales.
- Validación con cliente real de RC21: ingreso e interfaz de selección visibles; no se confirmó spawn. RC22 corrige una incompatibilidad probable; requiere repetir la prueba real.

## 1.0.0-rc21 — autorización y primer spawn legacy

- RPC 129: solicitud vacía exacta, respuesta fiable ordenada uint32 (0/1). RPC 52: confirmación vacía; una transición World y un callback OnPlayerSpawn por ingreso.
- Clase 0 válida y snapshot de spawn inalterado; rechazo de solicitudes prematuras, duplicadas o malformadas. Callback opcional OnPlayerRequestSpawn Pawn y Lua: si ambos runtimes están activos, ambos deben aprobar.
- legacy_spawn=true es opt-in y requiere legacy_init=true; se mantiene loopback, límite de endpoints, lease diagnóstica, sin bases ni sincronización.
- Pruebas sintéticas nuevas de veto, replay, retransmisión, ACK explícito/inferido, clase modificada y cleanup. No se demuestra conexión gráfica.

## 1.0.0-rc20 — InitGame y previsualización de clase legacy

- RPC 139 con campos de inicialización bit a bit, nombre acotado, ID World, configuración local de tick, y 212 indicadores de modelos de vehículo; no incluye assets.
- Envío fiable ordenado en canal RPC 2, conserva el número exacto de bits y mantiene secuencia/índice durante retransmisiones.
- RPC 128: acepta una clase diagnóstica (0) con posición, skin y ángulo establecidos por los runtimes; prueba Pawn demo y Lua demo. Rechazo de clases no soportadas, duplicados, respuestas en cola y limpieza al agotar entrega.
- legacy_init=true es opt-in y requiere legacy_join=true. Solo loopback, sin almacenamiento persistente, sin cuenta, sin autorización de spawn ni sincronización.
- No se han ejecutado clientes gráficos reales; alcance experimental de laboratorio.

## Paquete 1.0.0-rc19.1 (motor RC19) — ajuste del test Windows

- La prueba con varios endpoints llenaba una tubería stdout de 4 KiB y bloqueaba el servidor; reproducción exacta en Linux con tubería de 4 KiB.
- Drenaje continuo del stdout durante la prueba. No modifica el motor ni reduce la cobertura.

## 1.0.0-rc19 — ingreso de aplicación experimental

- RPC legacy numérico 25 en envelope 20: lector acotado, versión 4057, token por endpoint, nombre ASCII permitido, formato de serial y extensión opcional de 32 bits.
- Tras prueba del transporte y señal de llegada, crea un World player una sola vez y despacha Connect a los runtimes activos. Verificado con Pawn demo.
- Rechaza nombres duplicados, cupo lleno, paquetes incompletos, intento por otro endpoint y versión 4062 (DL todavía pendiente). Sin volcar serial ni token.
- Desconexión y vencimiento liberan exclusivamente la generación de jugador creada por el adaptador; token nativo no disponible.
- legacy_join=true opt-in, solo loopback; almacenamiento persistente y MySQL deshabilitados. No es autenticación de cuenta, no incluye InitGame ni gameplay.

## 1.0.0-rc18 — comprobación legacy y envío fiable experimental

- RC17 decodificó la solicitud real del cliente: secuencia 0, fiabilidad 8 y 8 bits de payload; preparó ACK.
- Cola de un frame saliente por endpoint, retransmisión exponencial acotada y liberación mediante ACK válido.
- Desafío de compatibilidad aleatorio, verificación local SHA-1/transformación de formato, rechazo de respuestas erróneas. No es autenticación de identidad.
- Aceptación provisional del transporte solo tras verificar el desafío, con índice y token por endpoint; no se crea un jugador ni se despacha RPC.
- Configuración legacy_auth opt-in y únicamente en loopback. Tests de conexión sintética, secuencia, ACK y aislamiento.

## 1.0.0-rc17 — recepción de tramas y ACK legacy

- RC16 confirmó apertura y datagrama posterior (5 bytes) en el cliente real del usuario.
- Lector acotado de bitstream legacy: números de secuencia, tipos de fiabilidad, índice de orden, longitud comprimida, listas ACK y payload alineado.
- ACK de recepción para tramas fiables válidas de endpoints con cookie verificada; respuesta repetible y sin ACK de ACK.
- Rechazo atómico de fragmentación, datagramas truncados y rangos excesivos. El modo sigue siendo solo loopback.
- No hay autenticación de cliente, envío fiable, despacho RPC ni jugador autenticado.

## 1.0.0-rc16 — apertura UDP legacy experimental

- Negociación inicial con cookie de 16 bits, verificación de checksum y respuesta de apertura.
- Estado temporal por endpoint, 128 aperturas simultáneas como máximo y vencimiento de 10 segundos.
- Solo loopback y activación explícita; no crea jugadores, autentica ni habilita RPC o gameplay.
- Prueba UDP integrada en Linux y en la receta de validación Windows; preserva los bytes de Pawn.

## Paquete 1.0.0-rc15 (motor RC11) — Windows nativo verificado

- Los tres binarios provienen del artefacto probado en GitHub Actions, commit f7cf50bf5b8076e8427788d5984d4200091325b8.
- 14/14 integraciones Windows Server 2022; arranque, compilación Pawn y cierre desde el ZIP final de CI.
- Mantiene el alcance de RC14, sin cambios del motor o SDK.
- DLL opcionales de Lua, SQLite y MariaDB no incluidas ni probadas en Windows.
- .gitattributes preserva bytes y fin de línea de .pwn/.inc; paquete completo mantiene fuentes originales.

## Paquete 1.0.0-rc14 (motor RC11) — primeros binarios Windows x64

- Compilación cruzada Zig 0.15.2 de Nexus.exe, pawncc.exe y sample-plugin.dll.
- Verificación de PE32+ AMD64, enlaces e importaciones; prueba nativa independiente en GitHub Actions.
- No hay cambios en gamemodes ni SDK Pawn.

## Paquete 1.0.0-rc13 (motor RC11) — distribución Windows verificable

- Runtime MSVC estático, ampliación de suites Pawn sin depender de las DLL opcionales.
- Empaquetado AMD64 PE32+, ejecución de humo desde la distribución aislada y manifiesto SHA-256.
- Solo los ejemplos Pawn/Lua previstos; sin recopilación de gamemodes privadas.
- No se produjo EXE: falta un compilador Windows en este entorno.

## Paquete 1.0.0-rc12 (motor RC11)

- Detección de Visual Studio 2022 y revisión de la receta Windows.

## 1.0.0-rc11 — validación de diagnóstico UDP

- Límite de 1200 bytes aplicado al paquete completo; validación de puerto y timeout.

## 1.0.0-rc10 — diagnóstico de interoperabilidad
- Cliente de consultas UDP de solo lectura, validación estricta y prueba de integración.
- Compilación Linux actualizada; Windows pendiente de ejecución.

## 1.0.0-rc9 — índice espacial y API dinámica

- Índice de centros XY por cuatro bandas de alcance y dimensión para DYNAMIC/SCENE, índice especializado para CP.
- Actualización de buckets al mover, cambiar alcance o ámbito, destruir y desconectar. Getters internos de entidades dinámicas const.
- Siete nativas propias Nexus para posición, ámbito, alcance y conteo visible, en Pawn y Lua.
- Tabla directa jugador por ID, limpieza y reutilización verificadas.
- Comparación exhaustiva reproducible, pruebas UDP Pawn/Lua, compatibilidad del formato wire.
- Sin integración directa de clientes legacy, sin binario Windows.

## 1.0.0-rc8 — capturas coherentes de escena

- SCENE/SCENEEND autenticados para ME1 y ME2 con páginas inmutables de entidades.
- Estado ampliado de jugadores, vehículos, objetos clásicos y dinámicos.
- Generación de jugador, invalidación por dimensión/caducidad, límites de memoria y frecuencia.
- Cliente de diagnóstico: validación de páginas y reconciliación de IDs con generaciones.
- Pruebas unitarias de límites y pruebas UDP con gamemodes Pawn/Lua; recetas Make, CMake y Windows actualizadas.
- No modifica la API Pawn ni Lua ni añade transporte de juego legacy.

## 1.0.0-rc7 — puente de UI autorizado y VM

- Diálogos y GameText vía HTTP/ME2 en modo opt-in; respuesta hexadecimal
  de diálogo al motor, control de generación, epoch y serial.
- Diálogos de contraseña y demasiado grandes no se exportan.
- Corrección de shifts AMX de ancho de celda, error de dominio ante conteos
  inválidos; solucionado tiempo de expiración mayor al solicitado en GameText.
- Pruebas de host Pawn con HTTP simulado, gateway real con Pawn/Lua,
  y errores VM que no detienen el núcleo de servidor.

## 1.0.0-rc6 — ocupación y estado de movimiento

- 12 nuevas nativas Pawn y Lua, incluyendo gestión de asientos, velocidad,
  parámetros, matrícula, inventario por ranura y acciones especiales.
- Clientes nativos pasan asiento en ENTER y consultan VEHICLE/PLAYEREX;
  conductor controla movimiento, pasajeros siguen posición y ocupación.
- Pruebas reales UDP con tres sesiones y gamemode Pawn/Lua.

## 1.0.0-rc5 — identidad del ejecutable y escena clásica

- Nexus.exe como salida Windows (receta sin ejecutar); arranque Windows preparado.
- 12 nativas de escena clásica en Pawn y Lua; integración UDP y callbacks.
- Gateway ME2 con retransmisión, bytes extendidos y color de chat.
- Auditoría de migración histórica ampliada; no se modificó PerfectRolRP.
- Linux: pruebas de regresión y de escena clásica.

## 1.0.0-rc4 — base de datos y red fiable
- Conector MariaDB local opcional: API Pawn tipo R41, cache, charset, consultas asíncronas FIFO.
- ME2: secuencia, retransmisión, respuesta duplicada sin efecto duplicado.
- --check-config y bloqueo por defecto de bind no local.
- No hay recogida automática de fuentes Pawn.
- Persisten las limitaciones de interoperabilidad directa GTA y validación Windows.


## 1.0.0-rc3 — NEXUS-MP
- Marca NEXUS-MP, binario y demo de distribución.
- 20 nativas Pawn adicionales: sscanf (subconjunto) y 19 de streaming; las 19 también en Lua.
- Objetos, pickups, etiquetas, checkpoints; límites, filtrado, paginación, callbacks, limpieza por sesión.
- Pruebas de compilación real Pawn, Lua y preservación de bytes extendidos; regresiones.
- MySQL, transporte de juego legacy y ejecución Windows aún sin validar/implementar.

## 1.0.0-rc2 — paquete de interoperabilidad experimental
- 50 nombres de nativas nuevos en registro Pawn (total 147 incluyendo AMX core/float).
- Cadenas, format/printf, TimerEx con argumentos copiados, consultas, vehículos extendidos.
- Diálogos legacy paginados, mensajes de color y PlayerTextDraws en Pawn/Lua.
- Gateway opcional de eventos HTTP local a ME1, filterscript compilable.
- Auditoría estática de PerfectRolRP 1.0.1 y herramienta para fuentes Pawn.
- 8 suites de prueba; conexión directa legacy y Windows todavía pendientes.

## 1.0.0-rc1 — candidato local
- Perfil de jugadores, economía, spawn, armas, daño y respawn.
- Mensajes, comandos, diálogos con serial y HUD paginado vía ME1.
- SQLite clave/valor, callbacks de guardado y persistencia tras reinicio.
- Ejecución simultánea opt-in de Pawn y Lua con timers separados.
- Nuevos comandos de cliente y pruebas integradas.
- No hay interoperabilidad de juego legacy ni Windows validado.

## 0.4.0
- EntityStore de vehículos y objetos, dimensiones e interiores.
- ME1 VIEW/STATE y ENTER/EXIT. Streaming paginado por distancia y dimensión.
- 26 funciones de entidades y dimensiones en Pawn y Lua; callbacks de ocupación.
- Gamemodes demo y cliente CLI actualizados.
- Pruebas de múltiples sesiones, propiedad, paginación y límites de colecciones.

## 0.3.0
- VM AMX de 32 bits integrada, Pawn 3.10.11 y SDK inicial.
- Carga AMX compacta/no compacta; seleccionar gamemode Pawn o Lua.
- Nativas de jugadores, timers, logging y callbacks de Pawn.
- Gamemode Pawn compilada, configuración y pruebas.
- Cuota de opcodes y validación de cabecera preliminar.
- CMake para C/C++ y CTest validado en Linux.
- Se preservan Lua, ME1 y plugins propios.

## 0.2.0
- Lua 5.4, callbacks, timers y gamemode demo.

## 0.1.0
- Núcleo, red UDP, consultas legacy i/r/p, sesiones, ME1, consola y plugins.
