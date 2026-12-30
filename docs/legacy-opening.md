# RC16 / RC17: apertura y recepción UDP legacy experimental

La consulta del navegador y el intento de conexión del juego son rutas
distintas. El motor previo respondía a la primera. El adaptador independiente
de RC16 reconoce la solicitud UDP de apertura de la segunda.

La interfaz experimental usa el alfabeto fijo de bytes de la obfuscación legacy,
la máscara alternada del puerto de destino y su checksum. Referencia de
interoperabilidad: [openmultiplayer/RakNet, SAMPRakNet.cpp](https://github.com/openmultiplayer/RakNet/blob/master/SAMPRakNet.cpp)
y [identificadores de paquetes](https://github.com/openmultiplayer/RakNet/blob/master/Include/raknet/PacketEnumerations.h).
No se integra RakNet ni se importa su implementación de autenticación.
La cookie de apertura no es una credencial, ni cifra o autentica una sesión.

- Configuración explícita: legacy_handshake=true con bind=127.0.0.1.
- Entrada validada antes de asignar estado; máximo 128 endpoints pendientes.
- Cookie vinculada a IP y puerto del remitente; vence en 10 segundos.
- Respuesta de apertura solo tras verificar la cookie. Reintento idempotente.
- Consulta i/r/p y protocolo nativo siguen disponibles.
- No crea un jugador ni llama OnPlayerConnect. Registra una sola observación
  de datos posteriores por apertura verificada, sin volcar payloads crudos.
- Prueba de integración UDP: tests/legacy_handshake_integration.py.
  Simula datagramas a nivel de red, no ejecuta el cliente gráfico real.

RC17 incorpora el subconjunto descrito abajo. Pendiente: retransmisión de salida, autenticación, RPC, inicialización,
selección de clase, spawn y sincronización. Los clientes de juego pueden seguir
mostrando timeout. El modo es local y no es apto para despliegue público.

## RC17

La captura del usuario en RC16 confirma los tres indicadores de apertura:
cookie emitida, cookie verificada y un datagrama descifrado de 5 bytes.
El contenido exacto no fue capturado ni inferido como hecho a partir de su tamaño.

El lector NEXUS-MP implementa las reglas de formato de recepción de RakNet
legacy (referencia independiente pública: [ReliabilityLayer.cpp](https://github.com/openmultiplayer/RakNet/blob/master/Source/ReliabilityLayer.cpp),
[PacketPriority.h](https://github.com/openmultiplayer/RakNet/blob/master/Include/raknet/PacketPriority.h)
y [DS_RangeList.h](https://github.com/openmultiplayer/RakNet/blob/master/Include/raknet/DS_RangeList.h)).
No integra el código de esas implementaciones. Solo interpreta la interfaz
de paquetes no fragmentados y emite una confirmación ACK de transporte,
sin autenticar ni despachar el contenido.

- Máximo 32 tramas, 32 rangos ACK y 1024 números en el conjunto de rangos entrantes.
- Validación integral antes de cualquier ACK, con rechazo de tramas partidas,
  tipos no reconocidos, longitudes inválidas, rangos invertidos y colas truncadas.
- ACK solo para tipos de fiabilidad 8, 9 y 10; ordena y deduplica IDs.
  Un reintento recibe el mismo ACK. Los ACK entrantes no reciben un ACK.
- Se reconoce el tipo de solicitud de conexión 0x0b, sin ejecutar su payload.
- No se almacena el payload, no se loguean datagramas crudos.
- No se mantiene aún una cola de envío fiable, ni hay autenticación de sesión.
- La configuración sigue siendo local, experimental y no apta para exposición pública.
- Las pruebas verifican vectores en ambos sentidos y múltiples casos de rechazo.
