# Hoja de ruta desde 1.0.0-rc11

## Implementado
- Núcleo C++20, UDP, sesiones, tick, configuración, plugins propios.
- Consulta legacy SA-MP i/r/p (no conexión de juego).
- Pawn AMX 3.10.11, Lua 5.4, SDK y carga dual opt-in.
- Vehículos, objetos, mundos, interiores y streaming por consulta.
- Perfiles, spawn, salud, armadura, economía, inventario, daño experimental.
- Comandos, mensajes, diálogos, HUD, SQLite clave/valor.

- Subconjunto legacy de SDK: cadenas, timers, consultas, diálogos y PlayerTextDraws.
- Gateway opcional, probado con HTTP host simulado.
- Auditoría de dependencias de PerfectRolRP.

- sscanf Pawn y streaming dinámico (subconjuntos).

- ME2 fiable y subconjunto R41 de MySQL/Pawn (RC4).
- Escena clásica y UI de estado, gateway ME2 con texto extendido; nombre Nexus.exe configurado en Windows (RC5).
- Ocupación multipasajero, parámetros y velocidad lineal, ranuras de inventario y metadata de acciones (RC6).
- Gateway UI opt-in (diálogos y GameText), DRESPHEX, shifts AMX definidos y GameText con tiempo real (RC7).

- SCENE/SCENEEND: instantáneas multipágina con IDs de generación, reconciliación local, límites y privacidad (RC8).

- Índice espacial dinámico multibanda por dimensión, consulta directa de jugador y siete nativas Nexus (RC9).

## Para publicar una 1.0 estable
- [ ] Transporte interoperable autorizado para cada variante, handshake real,
      fiabilidad, RPC y sincronización; verificar con clientes originales.
- [ ] Completar MySQL R41 y validar contra servidor de base de datos real.
- [ ] Cobertura de API y plugins de cada variante (sin afirmar compatibilidad total).
- [ ] Windows (build y ejecución) y pruebas cruzadas.
- [ ] Cifrado, autenticación, integridad de sesiones, permisos, anticheat y auditoría.
- [ ] Simulación física completa, asientos por modelos reales, interpolación, replicación, indexado espacial de jugadores/vehículos/objetos clásicos.
- [ ] UI gráfica y gestión de assets autorizados.
- [ ] Pruebas de carga, fuzzing, seguridad, estabilidad y mantenimiento.

No utilizar RC9 como servidor de producción abierto a Internet.
