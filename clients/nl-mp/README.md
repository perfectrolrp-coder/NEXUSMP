# NL-MP 0.3.0 — cliente nativo de NEXUS-MP

Prototipo de escritorio independiente, sin GTA ni clientes de terceros.

## Windows
1. Extrae el paquete NEXUS-MP RC28 y el paquete NL-MP en carpetas separadas.
2. Inicia `start-nlmp-windows.bat` en la carpeta del servidor para la escena 3D nativa de prueba. `start-windows.bat` conserva la demo legacy habitual (no iniciar ambos con el mismo puerto).
3. Abre `NL-MP.exe`, pulsa Conectar a 127.0.0.1:7777 y usa un nombre distinto en cada instancia.
4. Haz clic en la vista. Mantén WASD/flechas: movimiento relativo a la cámara. Espacio: salto. Q/E o botones Girar: cámara orbital. Rueda del ratón: zoom. Vista 2D alterna al mapa de diagnóstico.
5. Prueba chat, /me, /do, /susurrar, /gritar. Pulsa Salir para desconectar.

## Mallas 3D propias
El servidor envía el ID y transformaciones de objetos por SCENE. Con `CreateObject(60001, x, y, z, rx, ry, rz)` se muestra la malla original `models/60001.obj` del cliente. El ejemplo 60002 es una baliza original. Para añadir una malla propia/autorizada, coloca un archivo `models/<ID>.obj` junto a NL-MP.exe y crea un objeto con ese ID desde Pawn/Lua. Reinicia el cliente para recargar. Se aceptan vértices XYZ (Z hacia arriba), triángulos y caras convexas de hasta 16 vértices. No tienen texturas, materiales, dependencias externas ni animaciones; el lector nunca carga archivos referidos por mtllib. Límite 128 KiB, 512 vértices y 1024 triángulos por modelo. IDs desconocidos muestran un prisma de referencia, no un modelo de GTA.

Los modelos de jugadores y vehículos son geometría abstracta original, no skins ni autos de GTA. El ID de skin en el servidor se conserva. El suelo es una cuadrícula a la altura fija configurada por el servidor. La escena de entidades se consulta cada 1.15 s; las posiciones de jugadores se consultan aproximadamente cada 0.10 s más latencia y se interpolan entre respuestas (hasta 12 jugadores, incluido el local). La interfaz limita las entidades/mallas visibles para proteger el rendimiento. Si salen de la escena, dejan de representarse. Render 3D por software, proyección de perspectiva, recorte del frustum, rotación, iluminación simple y ordenación de polígonos aproximada; no z-buffer.

Desde fuentes: Python 3.12 con Tkinter; `python clients/nl-mp/nlmp.py`. Solo loopback IPv4; prototipo sin autenticación de cuentas, cifrado, simulación de vehículos, terreno irregular, colisión entre jugadores, texturas, descarga de recursos ni despliegue público. EXE de desarrollo no firmado.

## Física experimental
Con `native_physics=true`, `physics_floor_z=13.6910` y `collision_models=60001:0.9:0.65:1.22,60002:0.5:0.5:2.1`, el servidor controla el movimiento. Los números tras cada ID son semiancho, semilargo y altura; no se calculan desde el OBJ. La caja se aplica a objetos verticales (rotación Z), no a mallas arbitrarias ni a vehículos. Los IDs no registrados son decorativos. No hay descarga de modelos ni predicción del cliente. Se conserva la conexión a servidores nativos previos sin física, con desplazamiento diagnóstico POS.
