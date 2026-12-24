# F1 en los estilos del menú y música personal (PAL port, 2026-11-29)

## El F1 con los estilos
- El F1 sigue el estilo elegido (F1 › Otros › Menús › «Estilo del menú», o las Opciones del menú online):
  **Clásico**: la ventana de siempre. **Estilo 1**: cósmico (cristal, píldoras doradas, Arale). **Estilo 2**: piedra
  agrietada (losas, cabecera naranja, barra de pizarra, Gohan Super Saiyan).
- Mismo contenido: las mismas pestañas y opciones, con las mismas funciones (`port/src/gs/ui.cpp`, `skin_window`).
  Las secciones van como botones a la izquierda (ratón, cruceta o L1/R1). A la derecha, el personaje del menú con su
  retrato original de la ISO del jugador, entero y con contorno negro; da un saltito al cambiar de sección. Debajo,
  qué contiene la sección. Abajo, la barra de botones y «Salir del juego».
- Las imágenes son las de `tbo/ui` (dibujadas por código). Con el renderizador OpenGL no se ha probado.

## Abrir el F1 con START
- **Mantén START 0,6 s** en el mando: el F1 se abre (y se cierra igual). Una **pulsación corta** de START sigue
  siendo del juego (pausa, confirmar): se le entrega al soltar el botón. START+SELECT y la tecla F1 siguen
  funcionando. Tras cerrar hay que soltar START antes de que vuelva a contar (no se vuelve a abrir solo).
- Ajuste `start_hold_menu` (1; 0 = START se pasa al juego al momento, como antes).

## Música personal (F1 › Audio › Música)
- «Música del juego: Activada / Desactivada» (`music_game`): apaga la música original (sus efectos, voces y
  escenarios siguen). Se aplica al momento.
- «Música personal: Activada / Desactivada» (`music_user`), «Carpeta» con «Elegir carpeta...» (el selector de
  carpetas de Windows; `music_user_dir`), «Orden: En orden / Aleatorio», «Volumen de tu música» (`music_user_vol`), y
  lo que suena con Anterior / Pausa / Siguiente.
- Formatos **MP3, FLAC y WAV** (los decodificadores de miniaudio que ya trae el port). OGG no.
- Sin cortes: suena en el motor de miniaudio, con su propio dispositivo e hilo de audio, aparte del sonido del juego.
  Las cargas, los menús y los combates no lo paran. La siguiente canción se abre en un hilo propio mientras suena la
  actual, y el hilo de audio pasa de una a otra en el mismo búfer, sin silencio. El orden aleatorio usa su propio
  generador: nunca el `rand` del juego. Solo es local: en línea no cambia nada.
- Los ajustes de texto admiten ahora rutas largas (hasta 511 bytes, 12 ajustes).

## Pruebas (este PC)
- Capturas reales del F1 (`BT3_UI_OPEN` + `BT3_UI_SHOT`): `mockups/f1_real_*.png` (estilo 1 y 2: Audio, Vídeo,
  Efectos).
- Música: una carpeta con tilde en la ruta («Música prueba») y dos canciones WAV de 4 s. Sonaron una tras otra
  durante 30 s en el menú principal (registro «music: ready», 9 cambios).
- Compila sin errores.
- No probado: mantener START con un mando físico (lo prueba el usuario), escuchar los cambios de canción a oído, MP3
  y FLAC reales, el selector de carpetas a mano.
