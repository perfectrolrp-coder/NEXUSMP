# RC16: apertura UDP legacy experimental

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

Pendiente: enmarcado fiable, confirmaciones, autenticación, RPC, inicialización,
selección de clase, spawn y sincronización. Los clientes de juego pueden seguir
mostrando timeout. El modo es local y no es apto para despliegue público.
