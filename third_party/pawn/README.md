# Pawn — dependencia de terceros (3.10.11)
Origen: https://github.com/openmultiplayer/compiler/tree/v3.10.11
Tag: v3.10.11
Commit: 38e9795439fff218fae5096d43c468acc2e513a1

Subconjunto de la distribución fuente necesario para compilar el compilador
pawncc y el intérprete AMX/core/float. Pawn se distribuye con la licencia
zLib/libpng en LICENSE.txt, y los archivos conservan sus cabeceras originales.
hashtable.h incluye sus propios términos MIT/Unlicense. El include float.inc
conserva el aviso de Artran, Inc.

Cambios respecto de upstream:
- source/amx/amx.c: bloque marcado Multiplayer Engine modification en el
  bucle ANSI del intérprete. Bajo ENGINE_AMX_GUARD consulta una cuota de
  instrucciones del host y comprueba límites de lectura del opcode. Se
  mantienen los avisos de copyright. No convierte AMX en un sandbox.
- source/amx/amx.c (RC7): ambos intérpretes C validan que el desplazamiento
  esté en 0..PAWN_CELL_SIZE-1 y operan sobre los bits sin signo de la celda.
  El desplazamiento aritmético rellena el signo explícitamente; los índices
  con desplazamiento usan suma sin signo. Los conteos fuera de rango generan
  AMX_ERR_DOMAIN, no UB del host. Se limita a estas instrucciones y no
  certifica que la VM sea segura contra toda entrada maliciosa.
- source/compiler/sc2.c: acumulación de literales binarios, decimales y
  hexadecimales en representación sin signo (wrap de celdas).
- source/compiler/sc3.c: desplazamiento de constantes en representación sin signo
  antes de retornar a cell; evita UB con constantes negativas en el compilador.
- source/compiler/version.h: generado a partir de version.h.in.
- Configuración de build: celdas 32 bits, sNAMEMAX=63, extensiones AMX
  dinámicas y property list deshabilitadas.
- Sistema de compilación y adaptador de runtime propios del motor.

No se reclama autoría de Pawn ni se deriva el motor de servidores de open.mp.
Los binarios se compilaron desde estas fuentes.
