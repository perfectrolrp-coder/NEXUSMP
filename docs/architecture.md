# Arquitectura

## Principios
- Núcleo C++20 con abstracción de sockets IPv4 en Windows / Linux.
- Modelo de estado común: los protocolos traducen mensajes a operaciones del mundo.
- Componentes integrados para el ciclo de vida y red; módulos dinámicos propios
  mediante ABI C versionada para futuras extensiones.
- Independencia de la presentación visual y de los protocolos de terceros.

```text
Cliente experimental      Consultas de listas SA-MP
        │ UDP                       │ UDP
        └────────── Network ────────┘
                       │
                  Protocol router
                   /          \
             Native ME1    Legacy query
                   \          /
                    World / Player
                        │
                      Core tick ─── Plugin ABI 1
                        │
                      Console
```

Los futuros adaptadores de juego SA-MP y open.mp deberán implementar su
transporte y sus contratos de sesión, serialización, replicación y sincronización.
No serán simples alias de las consultas actuales. El servicio de consulta
legacy se desarrolló según la documentación pública del protocolo:
https://open.mp/docs/tutorials/QueryMechanism (consultas i/r/p y, opt-in, c/d).

## Hilos y propiedad
- El bucle del servidor tiene propiedad exclusiva del mundo, sesiones, protocolos
  y plugins después del arranque. Por tick procesa un máximo de 128 datagramas.
- La consola interactiva envía comandos a una cola protegida por mutex.
- Los plugins reciben ticks en el hilo del servidor; no deben bloquear ni lanzar
  excepciones a través de la ABI C.
- Los adaptadores poseen estado específico de protocolo (retos, futuras secuencias).
  El identificador de jugador interno no depende de la versión del protocolo.

## Scripting implementado y futuro
ScriptRuntime gestiona carga, eventos, timers y cierre. Lua carga la VM
5.4 dinamicamente; Pawn integra la VM AMX de Pawn 3.10.11, celdas de
32 bits. El compilador pawncc se construye desde fuente. Ambas maquinas
virtuales usan World/TimerManager. Desde 1.0.0-rc1 pueden convivir en modo dual explícito
con timers independientes y el mismo World; los contratos por lenguaje se documentan por separado.

Los eventos se emiten de manera síncrona en el hilo del servidor tras la
operación del mundo (la conexión ya está registrada, la desconexión ya fue
eliminada). El cambio de posición hecho por scripting no emite un nuevo evento,
evitando recursión. Las posiciones del cliente sí disparan OnPlayerPosition.
Los timers se ordenan por vencimiento, con máximo 16 callbacks por VM y tick y sin
acumular disparos atrasados.

Una gamemode Lua o Pawn con error detectado se desactiva y sus timers se eliminan.
Pawn tiene una cuota de 200 000 opcodes por llamada; no es un sandbox. Hay límite
de memoria de Lua y de instrucciones interpretadas por llamada protegida,
pero no aislamiento de proceso ni garantía de tiempo límite para C nativo.

## Extensión
1. Crear implementación de Protocol.
2. Registrar su fábrica en el router y delimitar el formato del mensaje.
3. Traducir a operaciones del mundo sin exponer estructuras de transporte.
4. Añadir pruebas unitarias/integración, primero con clientes de prueba.
5. Verificar con los clientes reales antes de declarar compatibilidad.


## Entidades y visibilidad en 0.4.0

EntityStore contiene colecciones acotadas por tipo para vehículos y objetos.
World administra dimensión de jugadores, ocupación exclusiva de vehículos,
coordenadas y eventos. Los adaptadores Pawn/Lua llaman a la misma API.
El adaptador ME1 convierte VIEW, STATE, ENTER, EXIT y POS en operaciones
de World; no permite crear entidades directamente desde un cliente.
Las páginas de VIEW recorren IDs ordenados con cursor estable por tipo,
filtran por radio y dimensión y limitan tamaño del datagrama. No existe
una instantánea consistente en VIEW entre varias peticiones ni streaming push.
RC8 incorporó SCENE como alternativa de captura consistente.
Los cambios de scripting no reentran en la VM mediante callbacks; solo
ENTER/EXIT y POS procedentes del cliente disparan eventos de ocupación
y posición respectivamente. La desconexión libera el asiento.

## RC2 — SDK de migración y puente

El registro Pawn incorpora un subconjunto de operaciones de cadenas, formato,
TimerEx (con argumentos copiados), tiempo, consultas de estado y vehículos.
Los diálogos legacy y PlayerTextDraws se guardan como estado independiente
en World y se serializan por ME1; el runtime Lua comparte ese estado.
Los timers por VM permanecen separados y no hay reentrada.

bridge/ es un proceso opcional externo que traduce eventos HTTP autenticados
de un filterscript compilado a sesiones ME1. No es un protocolo legacy de
juego. Un host separado sigue siendo propietario de los clientes legacy.
Las generaciones y secuencias rechazan eventos atrasados; cada jugador
mapeado tiene socket y token propios.

No hay transporte RakNet integrado. Se pesquisó la documentación pública
de open.mp y su dependencia RakNet; no se pudo obtener y verificar el código
por la ruta de red disponible. No se incluye una implementación inventada
ni se afirma compatibilidad directa de juego.

## RC9: indexación dinámica y jugadores

El almacén dinámico guarda cada entidad en una celda de centros 2D, en una
banda según su alcance (hasta 128, 512, 2048 o 5000 unidades). Las celdas
miden 256, 1024, 4096 y 16384 unidades respectivamente. Cada búsqueda consulta
la celda vecina en cada eje (3x3) de cada banda no vacía y las cuatro
combinaciones de mundo/interior fijo o comodín. Después se comprueba la
distancia 3D y el destinatario con las reglas originales. La lista se ordena
por ID y se aplica el cursor exclusivo. No existe duplicación del mismo ID
entre buckets de un índice. Los checkpoints también tienen un índice propio
basado en min(tamaño, alcance) para evitar recorrer otros tipos.

El único propietario mutable del índice es DynamicStore. Los cambios de
posición, ámbito o alcance insertan los nuevos buckets antes de eliminar los
antiguos, con rollback si la asignación falla. El borrado retira ambos índices;
los objetos apuntados a un jugador se eliminan al salir de la sesión.
La cuadrícula no indexa Z; la comprobación de altura es exacta al filtrar.
Memoria adicional O(entidades + celdas ocupadas). No es un índice general
de jugadores, vehículos y objetos clásicos, ni garantiza mejorar escenas
densas, alcances enormes o latencia bajo carga.

World conserva el mapa de sesiones por Peer y añade un vector de punteros
por ID. Las referencias a nodos de unordered_map sobreviven al rehash;
la admisión rellena el slot antes del callback de conexión y la salida
lo limpia antes de borrar el nodo y emitir desconexión. El lookup es O(1),
buscar el próximo slot libre es O(capacidad).
