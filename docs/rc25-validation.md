# RC25 — validación local
- RC24: el registro real proporcionado por el usuario incluyó RPC 52, paquete 207 aceptado, 2697 callbacks de posición y 80 timers posteriores al inicio de la sesión activa. RPC 101 observado sin ruta de chat.
- RC25: RPC 101 y 50 entrantes y RPC 93 saliente. Solo sesiones con spawn; textos de hasta 120 bytes; callbacks Pawn/Lua; retorno 0/false veta difusión o indica comando no manejado. Chat global entre sesiones legacy con nombre de emisor, mensajes de script privados y globales, fragmentación lógica de mensajes de más de 144 bytes.
- Make Linux, versión de binario 1.0.0-rc25. 27/27 pruebas locales (3 unitarias + 24 scripts Python), incluidas Lua y conector MySQL de prueba.
- Fixture chat: dos endpoints independientes, bienvenida, veto, comandos, retorno nil Lua, bytes extendidos, RPC de un carácter, longitudes y controles inválidos, reintento idéntico, replay y más de 64 mensajes por sesión.
- Comparación RC24/RC25: 26 fuentes .pwn/.inc byte por byte idénticas; no se cambian la skin 188 ni las coordenadas predeterminadas.
- Pendiente comprobar chat en un cliente real SA-MP 0.3.7-R2. No hay avatares remotos, diálogo legacy ni sincronización vehicular; la sesión sigue siendo experimental y loopback.
