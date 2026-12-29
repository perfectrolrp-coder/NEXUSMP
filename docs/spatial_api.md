# NEXUS-MP RC9: indexación de entidades dinámicas

Esta extensión corresponde al SDK propio del motor; no es el plugin Streamer
binario ni una implementación completa de su API de datos. Se mantiene el
subconjunto anterior y el mismo formato de datagramas DYNAMIC/SCENE.
Las nativas nuevas están en nexus_streamer.inc y se importan con <nexus>.

## Tipos

| type | Entidad |
| --- | --- |
| 0 | Objeto dinámico |
| 1 | Pickup dinámico |
| 2 | Checkpoint dinámico |
| 5 | Etiqueta 3D dinámica |
| -1 | Todos (solo en el conteo) |

ID 0 es inválido. Un ID válido de otra clase o de entidades clásicas
(pickup/etiqueta legacy) es rechazado. Los ID no se reciclan durante el
proceso, aun cuando se mueva o cambie el alcance de la entidad.

## Pawn

    native bool:NexusSetDynamicItemPosition(type,id,Float:x,Float:y,Float:z);
    native bool:NexusGetDynamicItemPosition(type,id,&Float:x,&Float:y,&Float:z);
    native bool:NexusSetDynamicItemScope(type,id,worldid,interiorid,playerid);
    native bool:NexusGetDynamicItemScope(type,id,&worldid,&interiorid,&playerid);
    native bool:NexusSetDynamicItemStreamDistance(type,id,Float:distance);
    native Float:NexusGetDynamicItemStreamDistance(type,id);
    native NexusCountVisibleDynamicItems(playerid,type=-1);

- SetPosition: mueve cualquiera de los cuatro tipos (coordenadas finitas,
  -20000..20000); no cambia rotación ni tamaño. SetDynamicObjectPos anterior
  también actualiza el índice. No interpola.
- SetScope: worldid -1 o 0..1000000, interiorid -1 o 0..255, playerid -1
  o 0..255. -1 significa comodín. El destino puede ser un slot actualmente
  desconectado (mismo comportamiento que al crear). Las entidades de
  destinatario fijo se eliminan al desconectarse ese jugador.
- SetStreamDistance: radio finito >0 y <=5000 unidades. No modifica el
  drawDistance, ni el tamaño de un checkpoint. La visibilidad mantiene la
  comprobación esférica 3D y las restricciones de dimensión/destino.
- Getters de posición y ámbito: true/false; no escriben las referencias
  si falla el tipo, ID o validación de memoria AMX.
- GetStreamDistance: devuelve la distancia o -1.0 si no existe ese tipo/ID.
- CountVisibleDynamicItems: cuenta las entidades visibles al jugador
  conectado por las reglas del motor, no las renderizadas por un cliente.
  Type -1 (por defecto) cuenta las cuatro clases, sin entidades legacy.
  -1 indica jugador inválido o tipo no soportado.

Todos los setters devuelven false si los argumentos no son válidos y no
cambian la entidad. La indexación se actualiza en el mismo hilo de simulación.
Los cambios de checkpoints se reflejan en callbacks de entrada/salida
durante el tick correspondiente, no como callbacks síncronos de setters.

Ejemplo Pawn:

    new objectid = CreateDynamicObject(1000, -8000.0, 0.0, 0.0,
        0.0, 0.0, 0.0);
    NexusSetDynamicItemPosition(STREAMER_TYPE_OBJECT, objectid, 30.0, 0.0, 0.0);
    NexusSetDynamicItemScope(STREAMER_TYPE_OBJECT, objectid, 0, 0, -1);
    NexusSetDynamicItemStreamDistance(STREAMER_TYPE_OBJECT, objectid, 200.0);

## Lua 5.4

Los setters tienen los mismos nombres y argumentos posicionales, retornan
true/false. GetPosition(type,id) retorna x,y,z o nil. GetScope(type,id) retorna
world,interior,player o nil. GetStreamDistance(type,id) retorna radio numérico
o -1.0. CountVisibleDynamicItems(playerid[,type]) retorna entero o -1.

    local id = CreateDynamicObject(1000, -8000, 0, 0, 0, 0, 0)
    assert(NexusSetDynamicItemPosition(0, id, 30, 0, 0))
    assert(NexusSetDynamicItemScope(0, id, 0, 0, -1))
    assert(NexusSetDynamicItemStreamDistance(0, id, 200))
    local x,y,z = NexusGetDynamicItemPosition(0, id)

## Rendimiento y límites

La cuadrícula de cuatro bandas de radio almacena una entrada de centro
por entidad. El índice de checkpoints utiliza min(size,streamDistance).
Se consultan celdas vecinas y combinaciones de dimensión wildcard; se
filtra exactamente en 3D y se ordenan candidatos por ID. Las pruebas
comparan la salida con búsquedas exhaustivas (semilla fija), casos de
borde y cambios de ámbito, distancia y posición.

En la distribución de prueba de 8192 objetos de radio 120 distribuidos
cada 400 unidades se examinaron 4 candidatos para la posición (0,0,0),
con 1 visible. Esta medición es de candidatos, no de tiempo de CPU ni FPS.
Escenas concentradas o radios extensos pueden producir muchos candidatos,
con sobrecoste de estructuras y ordenación; no garantiza un factor de
aceleración global. Las entidades clásicas y jugadores siguen con
escaneo de visibilidad; el ID de jugador sí se resuelve directamente.
El servidor no incorpora física, cliente gráfico, interpolación ni
protocolo de juego SA-MP/open.mp.

Véase tests/spatial_index_unit.cpp y tests/spatial_integration.py.
