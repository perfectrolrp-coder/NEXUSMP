# RC28 / NL-MP 0.3.0 — alcance técnico

La simulación de movimiento se activa solo para el protocolo nativo con
`native_physics=true`. Se rechaza combinarla con el handshake legacy.
El mapa de colisiones se declara manualmente en la configuración del servidor.
El renderizador usa únicamente geometría original o modelos OBJ locales
suministrados por el usuario, no recursos de juegos existentes.

La entrada se expresa como ejes enteros normalizados [-1000,1000] y salto 0/1.
El servidor limita la velocidad a 4 unidades/s, simula gravedad y salto
y mantiene una concesión de entrada de 420 ms. Los comandos POS/ENTER del
cliente no permiten imponer posiciones en este modo. Los scripts conservan
la capacidad de posicionar al jugador y congelarlo. Se resuelve colisión con
cajas verticales de objetos estáticos y dinámicos; sus transformaciones y
dimensiones alteran el alcance de colisión y visualización. No hay física de
vehículos, colisiones entre jugadores, terreno con relieve, rotación de
colisión X/Y, ni seguridad de producción. El suelo es plano y común a las
dimensiones. El cliente interpola snapshots de hasta 12 jugadores y actualiza
el resto de la escena por el mecanismo SCENE previo. No hay sincronización
push ni descarga de mallas. No es una implementación de físicas GTA.

Pruebas: `tests/physics_integration.py` ejecuta dos sesiones UDP contra el
servidor compilado con Pawn; `tests/render3d_unit.py` cubre validación de OBJ,
proyección, snapshots e interpolación; el empaquetado Windows ejecuta
`NL-MP.exe --smoke-test` contra Nexus.exe con el modo físico activo. Los
resultados concretos de CI y manifiestos pertenecen al commit/artifact
correspondiente, no se presupone un resultado de Windows.
