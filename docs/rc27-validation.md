# RC27 / NL-MP 0.2.0 — validación local

- Make Linux x86_64, binario NEXUS-MP 1.0.0-rc27.
- 29/29 pruebas locales: 3 unitarias C++ y 26 scripts Python, incluidos Lua y MySQL de prueba. Prueba NL-MP ampliada con /w, /susurrar, /s, /gritar, /me, /do, límites (5/50/20), dimensión, veto, opt-out y cruce native/legacy. El worker obtiene tres capturas consecutivas sin desconexión, incluso al mover.
- Prueba unitaria del renderer: OBJ acotado, rotación, recorte de perspectiva, jugador remoto, modelo propio y fallback, eliminación de entidades al cambiar escena.
- Smoke de la demo nativa: cinco entidades reales del AMX incluyendo tres instancias de las mallas OBJ originales, movimiento, chat, /me y dos capturas. La generación de polígonos se verifica desde los datos reales de SCENE. La interfaz Windows y el binario final se comprueban mediante el pipeline.
- Los 26 archivos .pwn/.inc preexistentes mantienen sus bytes y demo.amx no se modifica. Se añade un AMX de prueba independiente, compilado desde una nueva fuente ASCII.
- NL-MP emplea render 3D software y una cuadrícula sintética, mallas locales y primitivas originales; no es mundo físico, ni assets de GTA ni soporte de 0.3.DL. No hay colisiones, animación, descarga de modelos, texturas, z-buffer, autenticación o cifrado.
- Repositorio: consultar los resultados CI por commit. Ninguna prueba automatizada sustituye una prueba gráfica del cliente SA-MP real.
