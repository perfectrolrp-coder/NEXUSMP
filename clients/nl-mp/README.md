# NL-MP 0.1.0 — cliente nativo de NEXUS-MP

Prototipo de escritorio original; no requiere GTA ni un cliente de terceros.

## Windows
1. Extrae por separado el paquete NEXUS-MP RC26 y el paquete NL-MP.
2. Inicia el servidor con `start-windows.bat` desde la carpeta del servidor.
3. Abre `NL-MP.exe`. Conserva 127.0.0.1:7777 y escribe un nombre distinto por cliente.
4. Pulsa Conectar. El mapa y la tabla muestran entidades recibidas del servidor.
5. Haz clic en el mapa y usa WASD/flechas para desplazarte. Introduce texto o /help en la barra inferior. Abre una segunda instancia con otro nombre para probar el chat de proximidad.
6. Pulsa Salir para cerrar la sesión.

Desde fuentes: Python 3.12 con Tkinter; `python clients/nl-mp/nlmp.py`.
El protocolo ME2 reintenta la misma secuencia y abandona si el resultado es incierto.

## Alcance
Vista 2D de diagnóstico, escena SCENE validada, posición explícita, mensajes de chat y comandos. El radio dibujado de 20 unidades es una referencia para la configuración predeterminada, no una lectura de la configuración remota. Los colores proceden del servidor. No hay renderizado 3D, modelos o colisiones, físicas, interfaz de inventario, vehículos manejables, autenticación de cuentas, cifrado ni soporte de servidores remotos. No instalar en producción. Solo loopback. EXE de desarrollo sin firma digital.

El futuro renderer propio podrá consumir las mismas capturas SCENE; los modelos se incorporarán mediante un catálogo de recursos originales/autorizados.
