# NEXUS-MP RC3: compatibilidad incremental

Esta API es una implementación propia de un subconjunto documentado de las
interfaces Pawn usadas en servidores legacy. No carga los plugins binarios
sscanf/Streamer de SA-MP/open.mp. No es un reemplazo transparente de esos
plugins y el protocolo de juego de los clientes originales sigue pendiente.

## Pawn
Importar `<nexus>` para el SDK completo de NEXUS, o únicamente
`<nexus_sscanf>` y `<nexus_streamer>` según necesidad. Evitar declarar
nativas duplicadas incluyendo simultáneamente los includes originales.

### sscanf
`sscanf(input[], format[], ...)`: 0 éxito, 1 error; las salidas quedan intactas
si falla el análisis o la validación de memoria AMX. Subconjunto:
- `i`, `d`: entero decimal de 32 bits con signo.
- `f`: float finito; `l`: true/false o 1/0; `c`: un byte.
- `b`, `h`, `x`: binario o hexadecimal hasta el máximo entero positivo.
- `s[n]`: cadena no empaquetada de hasta n-1 bytes, con terminador NUL.
  El último campo s sin delimitador recoge el resto. No trunca.
- `u`: ID conectado, nombre completo (sin importar mayúsculas ASCII) o
  prefijo único. Si no existe o es ambiguo devuelve error.
- Mayúsculas I/D/F/L/C/B/H/X/U/S con valor por defecto entre paréntesis.
  Ejemplo: I(100)S(ninguno)[32]; U(65535) permite ese sentinel si falta el campo.
- `p<,>`: delimitador simple sustituyendo separación por espacios.
  `{...}`: consumir campos sin salida; `'literal'`: coincidencia exacta
  en posición actual (no búsqueda arbitraria).
- Entrada hasta 4096 bytes, formato hasta 256, 64 parámetros de salida,
  array declarado por el llamador de 1..1024 celdas. La VM comprueba el
  intervalo de memoria, pero el tamaño real del array depende del llamador.
- Los bytes 128..255 se conservan; no se recodifica a UTF-8.
- Especificadores no reconocidos, formatos mal cerrados, tipos incorrectos,
  overflow y salidas ausentes fallan. Sin soporte de arrays/enums anidados,
  strings empaquetados de salida, opciones globales, callbacks de conversión,
  delimitadores múltiples ni paridad completa con el plugin original.

```pawn
#include <nexus>
new amount, Float:ratio, name[32];
if (sscanf("50 1.25 Tester", "ifs[32]", amount, ratio, name))
    EngineLog("Invalid parameters");
```

### Streamer
19 nativas de streaming: creación, destrucción y validación de objetos,
pickups, etiquetas 3D y checkpoints; lectura/escritura de posición y rotación
de objetos; actualización de texto/color; visibilidad y estado de checkpoint.
Los nombres y firmas se encuentran en sdk/pawn/include/nexus_streamer.inc.
ID 0 significa error; los IDs son monotónicos y comunes a las cuatro clases.
No se reciclan durante el proceso. El tipo de entidad se verifica incluso al
borrar. Límite global 8192 y máximo 512 checkpoints, ID hasta 1000000.
Distancia de streaming máxima 5000, posición ±20000, rotación ±360,
mundo 0..1000000, interior 0..255, jugador 0..255. -1 denota comodín.
Etiquetas con hasta 144 bytes; se serializan en hexadecimal.
Se rechazan áreas distintas de -1, adjuntos y LOS distinto de cero.
Modelos de objetos/pickups positivos hasta 20000; no hay modelos DL personalizados.
Para evitar que una sesión herede datos de otra al reutilizar un slot,
las entidades privadas (playerid fijo) se borran al salir ese jugador.
La selección de CP que contiene al jugador prioriza priority y luego distancia.
Se emiten OnPlayerEnterDynamicCP y OnPlayerLeaveDynamicCP en el tick siguiente;
la prueba no representa un checkpoint visual de un cliente GTA.
OnPlayerPickUpDynamicPickup requiere sesión, jugador vivo/controlable,
entidad visible, distancia de 3 unidades y cooldown de un segundo por jugador.
El gamemode decide recompensas y destrucción; no se otorgan automáticamente.

Sin movimiento interpolado de objetos, materiales, áreas dinámicas,
race checkpoints, adjuntos, LOS, callbacks de render, visibilidad exacta
por límites del cliente ni indexación espacial de todas las clases del mundo. Los objetos y
text labels llevan priority en la respuesta; no hay política completa de
descarte prioritario. El índice separado de CP evita recorrer objetos para
los callbacks. RC9 incorpora una cuadrícula dinámica también a las consultas
DYNAMIC y SCENE; véase docs/spatial_api.md.

## Lua 5.4
Las mismas 19 funciones originales de streaming y las siete propias de RC9 se registran con los mismos nombres
y argumentos posicionales. Los getters de vectores retornan x,y,z o nil.
Las operaciones booleanas retornan true/false y las creaciones ID/0.
Callbacks con playerid y entityid, iguales a Pawn; sscanf es Pawn-only,
Lua dispone de sus funciones de cadenas.

## Compatibilidad de bases de datos (histórico RC3)

En RC4 existe un subconjunto de MySQL para Pawn: docs/mysql_api.md.
SQLite sigue siendo el almacenamiento local opcional. Se detectó e
inicializó MariaDB Connector/C 3.4.10 vía libmariadb.so.3 en Linux:
no hay mysqld/mariadbd ni headers instalados en este entorno. No se ejecutó
ninguna consulta contra una base real. mysql_connect, mysql_tquery,
cache_* y la emulación R41 siguen pendientes. No se introducen stubs que
finjan resultados ni se incluyen credenciales.

## Referencias públicas de interoperabilidad
- Documentación de sscanf: https://github.com/Y-Less/sscanf
- Include y documentación de Streamer: https://github.com/samp-incognito/samp-streamer-plugin
- Documentación de plugin MySQL R41: https://github.com/pBlueG/SA-MP-MySQL
Solo se usaron las interfaces públicas para definir el subconjunto.
