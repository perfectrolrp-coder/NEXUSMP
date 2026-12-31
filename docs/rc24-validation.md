# RC24 — validación local
- RC23: captura y log del usuario confirmaron el spawn gráfico, seguido de timeout.
- Demo Pawn/Lua y spawn predeterminado del World: 1263.2261, -1563.6696, 13.6910, skin 188, ángulo 90. Los gamemodes conservan el control de su propio spawn. Las entidades de demostración no se trasladaron.
- Build Linux local con Make, versión de binario 1.0.0-rc24.
- 26/26 pruebas locales (3 unitarias + 23 scripts Python), con Lua, Pawn y conector MySQL de prueba. El caso legacy verifica posición y callback, actividad en reposo, secuencia modular, rechazo de duplicados, NaN, longitud inválida, datos prematuros y caducidad por inactividad. RPC 128 verifica los float32 exactos de las demos.
- Conservación de bytes: 25 fuentes .pwn/.inc intactas; demo.pwn ASCII antes/después, única sustitución de la llamada EngineSetSpawn. demo.amx recompilado.
- Pendiente de comprobar con cliente SA-MP 0.3.7-R2 real. No hay sincronización saliente a otros jugadores, vehículos ni anticheat. Solo loopback.
