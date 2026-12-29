# MySQL / MariaDB para Pawn (RC4)
La implementación es propia y usa las funciones públicas de MariaDB Connector/C.
No utiliza ni emula binariamente el plugin R41. El SDK <nexus_mysql> declara
un subconjunto de su API, también disponible mediante <nexus>.

## Activar
En la configuración de un servidor Pawn:
```
mysql_enabled=true
# mysql_library=/ruta/local/libmariadb.so.3
```
Instalar MariaDB Connector/C en el sistema (Linux: libmariadb.so.3;
Windows x64: libmariadb.dll, build aún sin validar). Se requiere una base
de datos existente. No se incluye un servidor de bases de datos ni credenciales.
Las conexiones están restringidas a localhost/127.0.0.1 por diseño; no hay
TLS remoto validado. LOCAL INFILE y multisentencias deshabilitados.
No se realiza ninguna comunicación con un servicio de NEXUS-MP.

```pawn
#include <nexus>
new MySQL:db;
forward OnAccountCount();
public OnAccountCount()
{
    new count;
    if (cache_get_value_index_int(0, 0, count))
        printf("Accounts: %d", count);
    return 1;
}
main() {}
public OnGameModeInit()
{
    // Sustituir por credenciales locales propias; no distribuirlas.
    db = mysql_connect("127.0.0.1", "app_user", "CHANGE_ME", "roleplay");
    if (db == MYSQL_INVALID_HANDLE) {
        new msg[256];
        mysql_error(msg, sizeof msg, MYSQL_INVALID_HANDLE);
        print(msg);
        return 0;
    }
    if (!mysql_set_charset("latin1", db)) return 0;
    mysql_tquery(db, "SELECT COUNT(*) FROM accounts", "OnAccountCount");
    return 1;
}
```
Elegir charset conforme al esquema real. latin1 es un ejemplo para fuentes
legacy; no convierte automáticamente archivos .pwn ni garantiza que la base
de datos emplee esa codificación.

## Semántica
- Un hilo de DB, FIFO, hasta 8 conexiones y 32 solicitudes asíncronas pendientes.
  mysql_tquery copia argumentos i/d/f/b/c/s; las callbacks se ejecutan en el
  hilo de la VM. No es mysql_pquery ni hay ejecución simultánea entre conexiones.
- mysql_connect, mysql_query, mysql_close, charset y escape/format con %e
  esperan al trabajador; pueden bloquear, incluso detrás de una consulta anterior.
  Usar tquery para SQL del juego. No hay reconexión automática.
- mysql_close devuelve 0 mientras existan consultas pendientes de entrega;
  OnGameModeExit debe planificar el cierre. El motor cancela los trabajos
  en cola al parar y espera al activo; no garantiza vaciar escrituras pendientes.
- mysql_init_options, mysql_set_option: SERVER_PORT, AUTO_RECONNECT=false,
  MULTI_STATEMENTS=false. Otras opciones son rechazadas.
- mysql_errno y mysql_error: handle 0 conserva el último error de conexión.
  Los errores asíncronos disparan OnQueryError; los exitosos con callback
  la invocan con su caché activa temporal. Guardar mediante cache_save.
- mysql_query devuelve un handle de caché si use_cache=true y éxito. Cero
  significa error o use_cache=false (consultar mysql_errno). cache_delete
  libera referencias. Hasta 16 caches guardadas por VM, ID monotónico.
- cache_get_value_name/index, int/float/bool/null, counts, field name, metadata,
  cache_set_result(0), cache_save/delete/set_active/unset_active.
  Campos NULL se consultan con cache_is_value_*_null; no se transforman en
  cadenas. Los datos de salida no se modifican en caso de error o truncamiento.
- Limitaciones: query 8191 bytes, 512 filas, 64 columnas, 8191 bytes por
  valor, 256 KiB de valores por resultado; no se devuelven datos truncados.
  Evitar SELECT sin LIMIT en tablas grandes. El conector consume el resultado
  restante al liberar la consulta; estos límites son de memoria de caché,
  no de tiempo total de ejecución del servidor SQL.
- mysql_format soporta %e con escape del conector, %s sin escape (solo para
  literales/fragmentos controlados), enteros, hex, binario, float, char y %%.
  No se escriben resultados de formato truncados. No hay API de consultas
  preparadas ni ORM. El desarrollador debe validar entradas y permisos.
- No hay mysql_pquery, ORM, queries desde archivo, SSL remoto, múltiples
  resultados, métricas de ejecución, emulación completa R41 ni MySQL en Lua.
  Usar los nombres de las nativas declaradas en nexus_mysql.inc.

## Validación
Se ejecutó Pawn compilado con Connector/C real, conexión TCP local a una
implementación de prueba del protocolo, lectura de resultados reales del
conector y errores controlados. Se verificaron argumentos copiados,
lectura por nombre/índice, NULL, int/float, bytes E9 F1, metadatos y escape.
El socket UDP atendió otro cliente durante una consulta de 700 ms.
NO se ejecutó SQL contra un servidor MySQL/MariaDB real. La prueba es de
protocolo y API, no de la semántica de un motor de base de datos.
Referencias de interfaz: https://github.com/pBlueG/SA-MP-MySQL y
https://mariadb.com/docs/connectors/mariadb-connector-c/api-functions/
