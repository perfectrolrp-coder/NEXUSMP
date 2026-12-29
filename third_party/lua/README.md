# Biblioteca Lua de terceros

`release/linux-x86_64/liblua5.4.so.0` es la biblioteca Lua 5.4 suministrada por
el entorno Linux Debian de compilación, copiada sin cambios del fichero
del sistema. Lua es software de terceros, no forma parte del código original
del motor. Se distribuye bajo los términos incluidos en COPYRIGHT.txt.

Sitio y código fuente upstream: https://www.lua.org/
Referencia de ABI: https://www.lua.org/manual/5.4/manual.html#4

Para utilizar una biblioteca alternativa, proveer un binario confiable del
runtime estándar Lua 5.4, con lua_Integer de 64 bits y lua_Number double,
de la misma arquitectura del proceso. Configurar lua_library con su ruta.
La DLL de Windows no se incluye ni se ha probado.
