# Escena clásica RC5
Disponible en Pawn mediante <nexus> y en Lua mediante funciones homónimas.
No se requiere Streamer para estas funciones. El renderizado aún depende de
un futuro cliente/adaptador; no se afirma interoperabilidad de GTA.
- CreatePickup/DestroyPickup: pickup estático, radio de visibilidad 200,
  filtro por mundo (-1 todos), control de distancia y cooldown por jugador.
  ID positivo, -1 en fallo. Los tipos se transmiten como datos, no simulan
  por sí mismos reglas del juego. Callback OnPlayerPickUpPickup.
- Create3DTextLabel/Delete3DTextLabel/Update3DTextLabelText: etiqueta estática
  global, máximo 144 bytes, distancia 0 < d <= 5000, mundo -1 o concreto.
  testLOS distinto de cero se rechaza: no hay geometría de colisión. ID
  positivo, 65535 en fallo. Sin etiquetas adjuntas ni player-specific.
- Los IDs estáticos comparten el espacio monotónico del store dinámico para
  la serialización DYNAMIC; 65535 se reserva y después de 65534 no se crean
  nuevos estáticos. No se permite destruir/editar estáticos con nativas
  dinámicas ni al revés. No es el esquema de índices del servidor clásico.
- SetPlayerCheckpoint/DisablePlayerCheckpoint/IsPlayerInCheckpoint:
  un marcador por jugador, radio 0 < r <= 500 y distancia euclídea 3D.
  Entradas/salidas en tick con OnPlayerEnterCheckpoint/OnPlayerLeaveCheckpoint.
  Reemplazar/desactivar no emite salida sintética. La consulta calcula
  ocupación actual; un jugador muerto no cuenta como dentro.
- SetPlayerMapIcon/RemovePlayerMapIcon: slots 0..99, tipo 0..63,
  estilo 0..3, color de 32 bits. Reemplaza el slot si ya existe.
- GameTextForPlayer/GameTextForAll: un texto activo por jugador (no cola
  ni capas por estilo), 1..60000 ms, estilos 0..6, máximo 144 bytes.
  El último reemplaza al anterior y se expone un serial monotónico.
  Colores, posiciones, tiempos y estilos se serializan, no se dibujan.
  Lua retorna booleanos para funciones de estado.

La capa de red rechaza bytes de control y parámetros inválidos. No se
recodifican textos heredados de Pawn. Se requiere prueba de cliente real.
