# Menús v5 (01-12-2026)

Mezcla de las tres propuestas de `mockups/v5`. Solo dibujo y navegación: no cambia el netcode, la simulación ni lo que hace cada opción.

- **Menú online** (`src/menu/port_tbo_mx.h`): nueve paneles inclinados; el elegido se abre con su emblema en órbitas y debajo hay una cadena
  de estrellas. Teclado, mando (también L1 / R1) y ratón (pulsar, rueda). Sigue `net_menu_fx` (Alto / Bajo / Sin) y los estilos 1 y 2.
- **F1** (`port/src/gs/ui_rows.h` y `skin_window` en `ui.cpp`): rueda de secciones, filas que cambian con izquierda y derecha, ayuda en
  español, buscador (Ctrl + F) y el combate visible a la derecha. El estilo clásico queda como estaba.
- **Demás páginas online**: barras inclinadas, más contraste en la elegida (Estilo 1) y fondo que se inclina hacia el cursor (`port_screen.c`).

## Pruebas
- `port/tools/pal/rows_test.cpp`: teclado, mando y ratón sobre las filas, y 20 000 entradas al azar, con ASan y UBSan. Se compila con clang++ de
  CLANG64: `-std=c++17 -fsanitize=address,undefined -DIMGUI_ENABLE_TEST_ENGINE -Iport/third_party/imgui`, ese archivo y `imgui.cpp`,
  `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp`, `-lSDL3`.
- Menú online: 59,9 imágenes/s antes y después. Netcode (120 ms, 30 de jitter, 5 %): 0 diferencias.

## Pendiente
- En la primera compilación faltó el primer panel en pantalla; no se ha vuelto a ver y no se encontró la causa.
- OpenGL gasta más memoria al recorrer los paneles (unos 920-965 MB frente a 540). Se probaron la caché de textos y los búferes de
  vértices, sin mejora, y se retiraron. Causa sin encontrar. Con Vulkan no ocurre.
- El nombre y la descripción de los mods son los de cada mod (en inglés los que trae el juego).

## v6 (01-12-2026)
- **Menú online: el Camino de la Serpiente** (`port_tbo_mx.h`, maqueta B de `pal_work/maquetas/online_v6.html`, elegida por el jugador). Las nueve
  opciones son estaciones de un camino que serpentea hacia la derecha hasta el planeta del Kaio. Goku SSJ4 vuela hasta la estación elegida y aterriza con
  un anillo de ki. Se dibuja por capas a partir de su retrato ORIGINAL (`TBO_BODY + 10`): aura de llamas, contorno, la parte de abajo fundida en una nube
  de ki porque el retrato acaba en los muslos, y algún rayo. El panel con la descripción y «Entrar» se pone en el lado contrario a Goku. Ratón: clic en
  la estación (otra vez para entrar) o en «Entrar». Sin su retrato original sale el luchador de antes.
- Velocidad fija al 120 % fuera del online (`Port_GameSpeed`, `plat_stub.c`). El control de F1 ya no existe y no se lee `game_speed`.
- Parpadeo al volver al online: los momentos guardados (`sMxAt`, el velo de `Cz_FxDraw`) eran de la visita anterior y `sTb->frames` vuelve a 0.
  Ahora se borran al entrar (`Mx_Reset`), y si alguno queda en el futuro se da por pasado. Prueba: 0 destellos (`flicker.py`).
- Pruebas: netcode (120 ms, 30 de jitter, 5 %): 0 diferencias. Arranque, menú online y combate de demostración desde la carpeta final.

## v7 (01-12-2026): Amigos y Replays
Maquetas: `pal_work/maquetas/amigos_v7.html`. Dos estaciones nuevas en el camino, después de Clasificatorio (`sCzStation` en `port_tbo_cz_pages.h`;
los números de las opciones antiguas no cambian).
- **Servidor** (`port/ranked/core.py`, `server.py`): tablas `asks` (solicitudes), `friends` (en los dos sentidos), `messages` (los últimos 100 de cada
  pareja; las palabrotas salen con asteriscos; solo Latin-1), `replays` (una por partida, la primera copia que llega). `matches` gana `team0`/`team1`
  (cada lado manda su equipo con su informe). Rutas `/r2/friends`, `search`, `friend_add`, `friend_answer`, `friend_remove`, `chat`, `chat_send`,
  `history`, `replay_put` (hasta 600 KB, en base64; esa ruta admite cuerpos de 1 MB) y `replay_get`. Quién está en línea: cualquier llamada en los
  últimos 45 s (memoria). Se guardan las replays de las 10 últimas partidas de cada jugador. No hay bloqueo. Pruebas: `Social` y
  `Served.test_social` en `port/ranked/test.py` (53 en total).
- **Juego**: `port/src/gs/net_social.c` (hilo propio con el token del clasificatorio, `Port_RankedAsk`). Páginas `TB_FRIENDS`, `TB_CHAT` y
  `TB_REPLAYS` en `src/menu/port_tbo_fr.h`.
- **Replays** (`net.c`): durante una partida clasificatoria cada copia guarda las entradas de los dos jugadores, blanco a blanco (`sLog`, como
  el anfitrión para los espectadores). Al terminar se comprimen (miniz): unos 3 KB. Se ven como un espectador cuyo anfitrión es el archivo
  (`Port_NetReplayPlay`, `replay_tick`). Controles: X pausa, cuadrado ×2, derecha +10 s, triángulo o círculo salir. R1 (vista) y START (menú
  del espectador) son los de siempre. Retroceder no se puede: la simulación solo va hacia delante.
- Prueba completa en este PC (servidor local, dos copias, `BT3_TEST_DIGESTS`, `BT3_TEST_REPLAY=<archivo>:<blanco>`, solo en compilaciones
  de prueba): la replay coincide con el combate en las 199 comprobaciones, sin diferencias.

## v9 (02-12-2026)
- Todo el online va al 120 %: búsqueda rápida, salas y clasificatorio (`NET_SPEED_STANDARD`, `rules_speed` en `net.c`). En la sala la
  fila de velocidad queda bloqueada (`Tb_RuleFixed`) y `net_lobby.c` usa siempre 120. Los dos jugadores necesitan esta versión.
- Replay: el ×2 (cuadrado) ahora dobla el ritmo (`Port_NetSpeedMilli`). Antes alternaba un fotograma sin imagen y otro con imagen, y la
  imagen se quedaba congelada. Hay una barra de tiempo (`Tb_ReplayBar` en `port_tbo.c`, `Port_NetReplayInfo` en `net.c`): izquierda y
  derecha eligen el momento, X va hasta él. Hacia delante corre sin imagen; hacia atrás vuelve al primer fotograma de la sesión
  (`Port_SessionRestart` en `state.c`) y corre sin imagen hasta ese momento. Las 244 comprobaciones coinciden con las de la partida
  (con un retroceso incluido).
- Al 120 % el combate da 36 imágenes por segundo (72 con «in-between pictures» a 60). En un monitor de 60 Hz no se reparten de
  forma pareja; en uno de 144 Hz sí.

## v10 (02-12-2026)
- FPS en línea: con «120» y «240» el combate en línea se quedaba en 60 (72 al 120 %). Tras un rollback el juego va un poco por
  detrás y deja ticks sin dibujar; `interp_fell` (`gs_draw.c`) lo tomaba por un PC lento y bajaba las imágenes intermedias a una
  por tick durante minutos. Ahora no baja si las imágenes que se muestran ocupan menos de medio tick. Medido en este PC (dos copias,
  rollback, 80 ms de ida y vuelta, ajustes del jugador a 3×): «120» pasa de 72 a unas 140 imágenes/s. «240» se queda en 72 en
  este portátil (cada imagen cuesta unos 3 ms a 3×). `BT3_OLD_FELL=1`: como antes. La pantalla del jugador es de 60 Hz.
- Perfil enlazado a la cuenta del clasificatorio: al guardar el nombre sin cuenta se abre la cuenta con ese nombre puesto (falta
  la contraseña); la fila «Cerrar sesión» es «Cuenta del clasificatorio» sin sesión y cierra la sesión con ella; con sesión el
  nombre es el de la cuenta (`net_ranked.c` lo guarda al entrar y al leer la cuenta); borrar el perfil cierra la sesión.
- Maquetas de selección de personajes y de escenarios: `pal_work/maquetas/v10_*.png` (`src/seleccion_v10.html`, `montar10.py`).
  El jugador eligió la B (Línea del tiempo) y la E (Bola de cristal).
- **Nuevas pantallas de selección** de los combates por equipos (`src/menu/port_tbo_sel.h`, llamadas desde `TeamSel_Draw` en
  `menu_e_b.c`). Solo cambia el dibujo: los botones hacen lo mismo que en el juego (`TeamSel_Input` sin tocar), así que en
  línea da igual si uno la tiene y el otro no. Personajes: la línea de las sagas (la del luchador del cursor encendida), los
  siete de la fila del juego como tiras con su retrato ORIGINAL, la del cursor abierta con sus formas; abajo los dos equipos
  (en línea, los del rival ocultos hasta el combate). Escenario: el dibujo del escenario que carga el juego dentro de una bola,
  los escenarios alrededor (izquierda / derecha recorren, arriba / abajo saltan 6, como las filas del juego) y la música.
  Lo que no tiene diseño nuevo lo dibuja el juego: placas de objetos y de trajes (encima), personajes creados y lista de
  música (pantalla original). Ajuste `sel_new` (F1 > Vídeo, «Nueva selección de personajes y escenarios»; 1 por defecto).
  Pruebas: dos copias en una sesión por equipos hasta el combate, 277 y 188 comprobaciones sin diferencias. Pendiente: el
  combate individual (CharSel, `menu_c_e.c`) sigue con la pantalla original.

## v11 (02-12-2026): Arena VS y Portales
El jugador no quedó contento con la Línea del tiempo y la Bola de cristal; de `pal_work/maquetas/v11_*.png` eligió la A
(Arena VS) y los Portales. Mismo archivo, `src/menu/port_tbo_sel.h`.
- **Arena VS** (solo dibujo, botones del juego): los dos luchadores completos a los lados con su color (naranja 1P, azul
  2P), entrando deslizados cuando cambian, con un brillo que respira; en medio la rueda de 5 filas del juego con la fila
  del cursor encendida y el cursor de cada jugador (o una flecha si está en otra fila); placas con nombre, saga y formas;
  equipos abajo con un estallido de ki al elegir. En línea se ven los dos (ya no se oculta el del rival).
- **Portales**: las imágenes de escenario del propio disco (`TBO_STAGE` + id, `Port_StagePixels` en `net_profile.c`,
  archivo 924 + id de la partición 1, 8 piezas de 128 x 256 unidas por `MenuLabels_TextureFileMosaic`), el escenario de
  fondo acercándose y fundiéndose al cambiar, sus horas del día con su imagen y los votos.
- **Botones nuevos del escenario** (`TeamSel_PortStage` en `menu_e_b.c`): izquierda / derecha de portal en portal (un
  escenario y sus otras horas son un portal; la música es el último), arriba / abajo la hora, con dos jugadores cada uno
  vota con su mando y si no coinciden `Rand_Range(2)` elige (igual en las dos copias). Como cambian lo que hace un botón,
  en línea vale el ajuste del anfitrión para los dos (`RULE_SELNEW` en las reglas, `Port_NetSelNew` en `net.c`).
- Pruebas: dos copias por equipos y con reglas de clasificatorio hasta el combate (votos iguales): 239, 300, 232 y 233
  comprobaciones sin diferencias. La ruleta (votos distintos) no se ha visto en una prueba.

## v12 (02-12-2026)
- Combate en línea: con los lados cambiados (el que se une ve su marcador a la izquierda, `Port_HudSwap`) la cara del
  siguiente luchador (panel de equipo, `HudTeam_SelectSide` en `src/battle/hud_a_b.c`) miraba hacia fuera en los dos
  lados. La cara es la de su lado (la del lado 1 ya mira al otro sentido): ahora se gira según el lado de los datos, no
  según el sitio. Comprobado con dos copias a la vez: las dos pantallas iguales.
- Portales: la vista sigue el cursor de quien mira (el jugador 2 veía el del 1); animaciones: la fila se desliza, el
  elegido salta, sello «VOTADO», destello al cambiar la hora y ruleta que gira y se para en el voto ganador.
- Maqueta C de personajes («El Torneo»: `pal_work/maquetas/v11_pC.png`), pendiente de visto bueno.

## v13 (02-12-2026): la Línea del tiempo a pantalla completa y la revelación
- Personajes: vuelve la Línea del tiempo (el jugador la prefirió a la Arena VS y al Torneo, `v11_tB.png`), pero cada
  jugador ve solo su elección, a pantalla completa (`Sel_ShownSide`): en línea su copia; en el mismo PC eligen por
  turnos (el mando 2 no hace nada hasta que el 1 tiene su equipo listo, `TeamSel_Input`, solo sin conexión). Del otro
  solo se ve cuántos lleva; tampoco sus placas de objetos ni su panel.
- Revelación (`v11_tR.png`): al terminar los dos, 210 fotogramas con los dos equipos frente a frente, las cartas
  girando una a una y una cuenta atrás; mientras, ningún botón del escenario (`gPortSelReveal`, `TeamSel_PortStage`).
  Sigue la regla del anfitrión, como los portales.
- Velocidad sin conexión comprobada: 71,9 tics por segundo real (120 %).
- Prueba: dos copias en línea hasta el combate, con votos distintos (la ruleta eligió): 276 y 254 comprobaciones sin
  diferencias. Los turnos en el mismo PC no se han probado con dos mandos.

Segunda entrega: «Controles» y «Mods» en español y con las filas; ratón en las páginas interiores (clic, rueda, botón derecho para volver);
Estilo 2 con letras claras en la opción elegida. Prueba del ratón: `BT3_TEST_MOUSE` (solo con `BT3_TESTING=1`).
