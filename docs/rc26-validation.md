# RC26 / NL-MP 0.1.0 — validación local

- Compilación Make Linux x86_64, binario `NEXUS-MP 1.0.0-rc26`.
- 28/28 pruebas locales (3 unitarias C++ + 25 scripts Python), incluyendo Lua y MySQL de prueba.
- NL-MP: sesión ME2 real, GETPOS/POS, SCENE con jugadores, objetos y vehículos, texto CP1252, chat nativo/legacy bidireccional, radio exacto de 20 unidades, atenuación, separación de altura/mundo/interior, veto Pawn, opción sin difusión automática y mensajes globales de script.
- Smoke CLI de NL-MP: conexión, escena, movimiento y eco de chat. La interfaz Tk y el binario x64 se verifican mediante el job de Windows; no se ha probado gráficamente en SA-MP 0.3.7-R2.
- 26 archivos .pwn/.inc idénticos byte por byte respecto de RC25; spawn inicial de la demo y del World sin cambios.
- La vista NL-MP es 2D de diagnóstico; no hay colisiones/render 3D, assets externos, cuenta, cifrado ni despliegue público.

El pipeline construye el servidor y valida Windows; el cliente tiene otro artefacto y un smoke del ejecutable. Los resultados de CI deben consultarse por commit.
