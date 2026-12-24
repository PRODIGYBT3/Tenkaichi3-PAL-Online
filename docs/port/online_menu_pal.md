# Rediseño del menú online — Fase 0: análisis (2026-11-28)

Sin cambios de código. Backup: tag `backup-before-onlinemenu` (el árbol estaba limpio en `f3e6f9e`, no había nada
que commitear).

## 0. Hallazgo principal: las capturas no son de este proyecto

Las dos capturas de referencia ("Online Battle", Elo 3.422, 49 victorias / 20 derrotas, Mundo 42.º, Ecuador 1.º,
Vincular Discord, Cerrar sesión, Borrar cuenta, mascota robot) **no corresponden a nada de este código**:

- `grep` de `Discord`, `Elo`, `Vincular`, `Hall of Fame`, `Combate amistoso` en `src/`, `port/` y en la copia de
  referencia de z3xox/Tenkaichi3Decomp: 0 resultados (solo el enlace de Discord del README de upstream).
- El menú online de este proyecto es **"Tenkaichi Budokai Online"** (captura actual tomada con `BT3_TBO=1`):
  lista de 9 opciones — Quick Match, Ranked Match (SOON), Lobby, Join, Friends (SOON), Tournament (SOON),
  Replays (SOON), Leaderboard (SOON), Profile — con el presentador del torneo a la derecha y el texto abajo.
- El Perfil de este proyecto solo tiene **el nombre** (`net_name`).

Es decir: cuentas, Elo, rangos, victorias/derrotas, posición mundial/país, país, color de tarjeta, icono,
Discord, cerrar sesión y borrar cuenta **no existen aquí**: ni en el cliente ni en el servidor.

## 1. Cómo se dibuja hoy el menú y de dónde salen los datos

| pieza | dónde | cómo |
|---|---|---|
| páginas del menú online | `src/menu/port_tbo.c` (160 KB) | modo de pantalla propio del port (`src/menu/port_screen.c`), dentro del bucle de menús del juego; no es ImGui |
| imágenes | `port/tbo/ui/*.png` (en la release: `tbo/ui/`) | PNG dibujados por el renderer a resolución completa; tamaños en `include/menu/tbo_sizes.h` (`port/tools/tbo_sizes.py`) |
| ventanas y letra | ventanas del propio juego (`IconWin`, `MsgWin`) y su fuente (`Font_GetWidth`) | leídas de la ISO del jugador |
| textos | `tbo_strings.py`, `translations/` | inglés base, traducciones por archivo |
| nombre del jugador | `net.c` `Port_NetNameGet/Save`: ajuste `net_name` + `online_name.txt` | máx. 19 bytes (`NAME_LEN 20`), sin filtrar caracteres |
| matchmaking / lobbies | `port/src/gs/net_lobby.c`, `net_match.c`, `net_sign.c`; servidor `port/matchmaking/worker.js` (Cloudflare Worker de upstream, `odd-surf-0af7.bt3decomp.workers.dev`) | tablas `rooms`, `used`, `watchers`: códigos de sala, nombres, direcciones, región. **No hay jugadores, cuentas ni ratings** |

Además el servicio solo admite **releases oficiales firmadas** (clave de build, `net_sign.c`): esta build PAL no
pasa esa firma, así que Quick Match / lobbies por código contra el servidor real no están disponibles para ella
(ya figuraba como "no probado" en los informes anteriores). Online hoy: por dirección IP (Lobby → Host by Address
/ Join → By Address).

## 2. Retratos de personajes e icono

- Retratos grandes de la selección: archivo `0x2F9 + id de personaje` del AFS (`CHARSEL_FACE_FILE`,
  `include/menu/menu_d.h`), cargado con `File_Request` y `Sprite_Unpack` (`src/menu/menu_c_e.c`,
  `CharSel_UpdateFaceLoad`). Un archivo por personaje (las transformaciones comparten personaje base o tienen id
  propio según el juego).
- Iconos pequeños ("chips"): `MPACK_AT(res, 45)` del paquete de la selección (`chipPack`, id + 1).
- Ambos se leen de la ISO instalada del jugador (gamedata/), nunca del repo: compatible con el requisito.
- **Hoy no se guarda ningún icono elegido** (no existe la opción).

## 3. Qué habría que tocar y riesgos

| cambio | archivos | riesgo |
|---|---|---|
| nuevo aspecto del menú y del perfil | `port_tbo.c`, `port_screen.c`, `port/tbo/ui/` (arte nuevo generado por código), `tbo_sizes.h`, textos | bajo: es menú, fuera del combate. Hay que mantener el flujo de Lobby/Join/Quick Match intacto |
| mascota animada | `port_tbo.c` + PNG por capas | bajo (coste de dibujo pequeño) |
| icono / país / color / título guardados localmente | ajustes nuevos (`net_icon`, `net_country`, `net_card_color`), `port_tbo.c` | bajo |
| que el **rival** vea mi icono/país | el saludo de la sesión en `net.c` (donde ya viaja el nombre) o el lobby (`net_lobby.c`) | **medio**: cambia el protocolo; hay que hacerlo compatible con builds anteriores (campo opcional, como el retardo en bits libres) y solo **antes** del combate, nunca en los paquetes de input. Un id inválido → icono por defecto |
| Elo, rangos, victorias, ranking mundial/país, jugadores en línea, cola | servidor | **no se puede de verdad**: el servidor es de upstream, no tiene esos datos y esta build no puede usarlo. Opciones: (a) dejarlos marcados "Requiere servidor" y ocultos, (b) estadísticas **locales** (victorias/derrotas/racha contadas en este PC, sin valor competitivo), (c) montar un servidor propio (fuera del alcance: cuentas, seguridad, anti-trampas) |
| Discord, cerrar sesión, borrar cuenta | servidor + OAuth | **no se puede** sin cuentas; se quedarían desactivados con explicación |
| ping a la región | `net_match.c` ya mide región/ping del servicio | solo con el servicio; por IP se puede mostrar el ping del lobby |

Netcode / rollback: nada del menú está en el estado del juego ni en los paquetes de input; el único punto de
contacto sería el saludo previo al combate (arriba). Las pruebas de desync existentes (`net_test.ps1`,
`trace_compare.py`) cubrirían esa parte.

## 4. Resoluciones

El renderer dibuja los PNG de TBO a resolución completa y el menú se estira según "Widescreen menus"
(`Port_MenuTextNarrow`: 3/4 a 16:9). Objetivo: 16:9 (1280×720, 1920×1080, 2560×1440) como diseño base, y que 4:3,
16:10 y 21:9 no se rompan (anclar paneles a los bordes, márgenes seguros). Medición de FPS: `BT3_GS_VERBOSE`
(`frame_times.py`), el menú actual va a 60 fps.

## 5. Recomendación sobre el nombre

**Actualizado 2026-12-03 (v24): hasta 20 caracteres.** El campo del nombre pasa de 20 a 28 bytes en todos los
paquetes (`NAME_LEN` en net.c, `NAMEB` y `LOBBY_NAME` en net_lobby): 20 letras, el final, el perfil en los bytes
21..23 (`net_profile.c`, `PROFILE_AT`). `NET_VERSION` 8, `SPEC_VERSION` 2, `LOBBY_VERSION` 4 (el STATE del lobby
lleva los nombres desde el byte 620; las posiciones viejas 104 y 420 quedan vacías). Repeticiones: formato 2 (nombres
de 28); las de formato 1 (NET_VERSION 6/7, nombres de 20) se siguen viendo (`Port_ProfileFromOldName`). Los dos
jugadores necesitan v24. El servicio de emparejamiento recorta a 16 hasta que se publique `port/matchmaking/worker.js`
(`cleanName`, ya en 20) desde el panel de Cloudflare; el clasificatorio ya aceptaba 20.

(Antes:) Límite 19 bytes. Recomiendo: 3–16 caracteres, letras/números/espacio/`_-.`, sin espacios al inicio/final,
y **sí** un filtro básico local de palabras ofensivas (lista corta, en español e inglés, sin tildes ni
sustituciones tipo `4`→`a`), que avise y no deje guardar. No sustituye moderación en servidor.

## Fase 2: implementación de la propuesta C (2026-11-29)

### Cambios y archivos
| archivo | qué |
|---|---|
| `src/menu/port_tbo_cz.h`, `src/menu/port_tbo_cz_pages.h` | el estilo cósmico: lienzo de 1080 de alto (16:9 base, 4:3 adaptado, ultra-ancho centrado), hub, tarjeta, perfil con selectores, opciones, confirmación de borrado, mascota, guía de botones (mando PlayStation / otro mando / teclado con las teclas reales), efecto al pulsar, piezas para las demás páginas |
| `src/menu/port_tbo.c` | elige el estilo (`net_menu_style`), llama a las páginas nuevas, mascota en lugar del presentador, icono y bandera de cada miembro en la sala, validación del nombre (3–15, filtro) |
| `src/menu/port_screen.c`, `include/menu/port_screen.h` | `gPsSkin`: las piezas del kit (barras, ventanas, cursor) cambian a las cósmicas; el cursor respira y se recuerda para el efecto |
| `port/src/gs/net_profile.c` | perfil local (icono, país, color, título), récord local, el perfil tras el nombre, retratos originales verificados por CRC y su recorte, filtro de nombres, autoprueba (`BT3_PROFILE_SELFTEST`) |
| `port/src/gs/net.c`, `net_lobby.c` | el nombre lleva el perfil tras su final; el lobby copia los 20 bytes |
| `port/src/gs/gs_draw.c` | las texturas de los iconos (`TBO_FACE_*`) |
| `port/src/gs/menu_labels.c` | decodifica un retrato del disco a RGBA |
| `port/src/plat_verify.c` | `Port_VerifyIsOriginal` (tamaño y CRC del original) |
| `port/src/gs/gs_input.c` | último dispositivo usado y nombre de la tecla de cada botón |
| `port/src/gs/tbo_text.c`, `menu_translation.c`, `online_es_tab.h` | las frases en español del menú online |
| `src/battle/battle.c` | al terminar un combate online con ganador: el récord local (solo ajustes) |
| `include/menu/tbo_art.h`, `tbo_sizes.h`, `tbo_profile_tab.h` | las 20 imágenes nuevas, países y luchadores |
| `port/tbo/ui/cz_*.png` + `port/tbo/src/*` | arte original generado por código y sus generadores |
| `port/tools/pal/icons_original.py` | copia a `gamedata/icons_original/` los retratos originales (CRC) desde una ISO original |
| `port/tools/pal/{tbo_shots,menu_fps,window_shot,lobby_icons}.ps1`, `contact_sheet.py`, `ascii_src.py` | pruebas |

### Por qué no toca el combate ni la red
- Todo es dibujo y ajustes locales. La comprobación de desync compara valores del combate (vida, posición,
  reloj), no el menú. El récord se escribe en los ajustes, nunca en el estado del juego; no cuenta durante una
  resimulación y un final repetido en < 2 s (rollback) sustituye al anterior.
- El icono y el país viajan en los bytes libres del campo de nombre (20 bytes) que ya se envía: ningún paquete
  nuevo; una versión antigua no los lee. Un id desconocido = icono por defecto.

### Pruebas (este PC)
| prueba | resultado |
|---|---|
| red RTT 120 ms, jitter 30, pérdida 5 %, 50 s | differ 0 en los dos |
| nueva (anfitrión) ↔ anterior (invitado) | conectan, differ 0 |
| autoprueba de perfil | 7/7 (válido, ids desconocidos → por defecto, juego antiguo, 16 letras, nombre propio, récord con rollback, filtro) |
| sala de dos por dirección | cada uno ve el icono y la bandera del otro (captura) |
| navegación con mando simulado | hub → perfil (icono, color, país) → unirse → nueva sala → búsqueda rápida → opciones; guardado en ajustes y releído al reiniciar |
| FPS (ventana 1280×720, 50 aperturas/cierres) | antes 3780 fotogramas, 2,54 ms de trabajo; después 3780, 2,03 ms (60 fps) |
| memoria | antes 435–439 MB; después 509–510 MB, estable (sin fugas) |
| resoluciones | 1024×768, 1280×720, 1680×720 revisadas |

### No probado
Un combate online completo que termine con ganador (el combate demo de las pruebas no terminó: el contador se
comprobó con la autoprueba), búsqueda rápida y salas por el servidor (esta build no lo usa), dos PCs, Linux,
un mando real (solo pulsaciones simuladas), el recorte de cabeza en los 161 personajes (revisado en una hoja,
algunos salen con el pelo grande).

## Fase 3: el personaje y la vida del menú (2026-11-29)

Backup: tag `backup-before-menu-life`.

### El personaje: Broly, Super Saiyan Legendario (id 132)
- Por qué: es de DBZ, imponente y reconocible, y su aura verde encaja con el planeta y los dorados del diseño
  cósmico. Sobre todo: su retrato de la selección es **el original incluso en tu ISO modificada** (CRC del disco
  original), así que lo ve cualquiera con una ISO PAL o NTSC, sin la ISO USA. Kid Buu (117), Baby 2.ª forma (142) y
  Gogeta SSJ4 (54) están modificados en tu ISO: con ellos tu amigo no vería el personaje.
- Fuente: (b) el retrato del propio juego, leído de la ISO del jugador y verificado por CRC (`TBO_BODY`), animado por
  capas. (a) el modelo 3D no se usó: dibujar un modelo de combate en el menú exigiría cargar los archivos del
  personaje, el sistema de animación y la cámara del combate dentro de las pantallas del port, con su memoria y su
  estado; demasiado riesgo para el combate, el rollback y la memoria del menú.
- Capas: aura de llamas verdes que parpadean y suben, piernas quietas, torso que respira (algo más alto y estrecho) y
  se inclina (cuadrilátero texturizado, `Ps_TexQuadScreen`), flotación, partículas de ki. Reacciones: buscando partida
  el aura crece y tiembla de poder; rival encontrado, un salto y una onda; error, aura apagada, gris y hundido.
- En el menú principal se asoma de busto desde el borde inferior (donde estaba el muñeco); en las demás páginas,
  de cuerpo entero donde estaba el presentador; en la confirmación de borrar, triste.
- Respaldo: sin su retrato original (otra imagen, fallo de lectura, `BT3_TEST_NO_PORTRAITS=1`) flota la esfera de
  cuatro estrellas con su brillo; el menú sigue. El icono por defecto ya no es el muñeco: es la esfera.

### Vida del menú
- Rayo de energía: una banda de luz suave cruza cada botón de izquierda a derecha (`Ps_Sweep`), cada botón en su
  momento (la fase sale de su posición), el elegido más a menudo y más brillante; aparece y desaparece en el cruce
  (seno), nunca un destello.
- Botón elegido: aura que respira; al llegar a él, el brillo crece y se asienta (12 fotogramas); el rebote del hub.
- Pantallas: entrada con deslizamiento y fundido (como antes) y un velo breve al cambiar de pantalla.
- Fondo: deriva lenta del espacio (0,6 %), motas de ki que suben (24 / 8) y estrellas que se encienden y apagan en
  5–8 s; tenues y detrás de los paneles.
- Opciones › «Efectos del menú: Alto / Bajo / Desactivado» (`net_menu_fx`). Bajo: rayo solo en el elegido, menos
  partículas y llamas, sin deriva. Desactivado: nada se mueve (ni el personaje, ni rayos, ni efectos de pulsación).
- Además: los retratos se preparan como mucho de dos en dos por fotograma (antes 21 de golpe al abrir el perfil).

### Archivos
`src/menu/port_tbo_cz.h` (el luchador), `src/menu/port_tbo_cz_pages.h` (hub, perfil, opciones, páginas, fondo, velo),
`src/menu/port_screen.c` / `include/menu/port_screen.h` (rayo, nivel de efectos, cuadrilátero texturizado, brillo del
cursor), `port/src/gs/net_profile.c` (retrato completo, prueba sin retratos), `port/src/gs/gs_draw.c` (textura del
cuerpo, dos por fotograma, textura transparente), `include/menu/tbo_art.h` / `tbo_sizes.h`, `port/tbo/ui/cz_flame.png`,
`cz_sweep.png` (nuevas; `cz_mascot.png` quitada), `port/tbo/src/cosmic_assets.html`, `render_assets.ps1`.

### Pruebas (este PC, ventana 1280×720; recorrido = menú → Nueva sala → Unirse → Búsqueda rápida → Perfil, ×5)
| caso | fotogramas | trabajo medio | > 33 ms | memoria (20 s → final) |
|---|---|---|---|---|
| antes, menú en reposo | 1320 | 1,84 ms | 0,30 % | 465 → 714 MB |
| antes, recorrido ×5 | 5160 | 3,45 ms | 2,79 % | 585 → 564 MB |
| Alto, menú en reposo | 1320 | 2,40 ms | 0 % | 450 → 422 MB |
| Alto, recorrido ×5 | 5280 | 2,97 ms | 0,70 % | 493 → 516 MB |
| Bajo, menú en reposo | 1320 | 2,62 ms | 0 % | 449 → 422 MB |
| Bajo, recorrido ×5 | 5280 | 3,02 ms | 0,78 % | 493 → 519 MB |
| Desactivado, menú en reposo | 1320 | 2,46 ms | 0 % | 449 → 422 MB |
| Desactivado, recorrido ×5 | 5280 | 3,01 ms | 0,80 % | 493 → 521 MB |
| Alto, recorrido ×10 | 10380 | 3,07 ms | 0,86 % | 494 → 523 MB (se estanca: sin fuga) |

60 fps en todos (los fotogramas por segundo son los de la pantalla); los > 33 ms son entradas a páginas (texturas de
letras y retratos la primera vez). Otras pruebas: sin retratos → esfera, sin cierre ni errores; red RTT 120 / jitter
30 / pérdida 5 % differ 0; sala de dos por dirección y un combate empezado desde ella (los dos en la selección);
1280×720, 1680×720 (21:9) y 1024×768 (4:3) revisadas, sin textos tapados.

### No probado
Un mando real (solo pulsaciones simuladas de mando; el teclado comparte la misma lógica), la búsqueda rápida y las
salas por el servidor, dos PCs, Linux. Las capturas de ventana a veces salen negras (PrintWindow); se usaron las del
propio renderer.

## Fase 4: personajes completos, interruptor, sonidos, menú principal y fondo animado (2026-11-29)

Backup: tag `backup-before-menu-v4` (commit `ff42b9e`, antes de empezar).

### Problema 1: el estilo nuevo no se podía volver a activar — causa raíz
- El único interruptor del estilo estaba en el popup **Opciones del hub cósmico** (`port_tbo_cz_pages.h`). Con el
  estilo clásico el hub cósmico no se dibuja, y el hub clásico de TBO no tiene entrada de Opciones: una vez
  desactivado, no había ningún camino dentro del juego para volver (solo editar `bt3_settings.txt`).
- Arreglo: **F1 › Misc › Menús › «Estilo nuevo del menú: Activado / Desactivado»**, disponible en cualquier pantalla
  (menú principal, online, combate). Se guarda al momento (`net_menu_style`, 0 nuevo / 1 clásico) y se aplica en el
  mismo fotograma: cada menú lee el ajuste cada fotograma.
- Valor ausente, archivo ausente o dañado: **estilo nuevo** (solo el valor exacto `1` es clásico; `Cz_Style`,
  `MainMenu_Cosmic`, ui.cpp usan la misma regla).

### Personajes: control de calidad (todos completos o ninguno)
- `port/tools/pal/portrait_qc.py`: un retrato pasa si su parte visible (alfa > 16) deja un margen transparente ≥ 4 px
  con los cuatro bordes del 256 × 512. Hoja de contacto: `mockups/contact-sheet.png` (en `.gitignore`: está hecha
  con imágenes del disco del jugador, nunca se sube ni va en el zip).
- Resultado de los originales revisados: **pasan** Arale (156), Gohan niño (13), Gohan SSJ (18), Cell Jr. (109);
  **cortados**: Broly (132, toca los cuatro bordes: mano y piernas cortadas), Goku SSJ4 (10), Vegeta SSJ4 (38),
  Gogeta SSJ4 (54), Super 17 (144). Broly se retira.
- **Menú online: Arale** (id 156, retrato original del disco del jugador, verificado por CRC): figura entera (sin
  recortar, UV 28..366 de 512 con margen), flota y se inclina; **reacciona a cada movimiento del cursor con un gesto
  distinto del anterior** (8 tipos: salto, inclinación, estirón, aplastamiento, carrerilla, bamboleo, giro en arco,
  doble salto; nunca el mismo dos veces seguidas, con duración, fuerza y sentido al azar); al buscar se acerca, al
  encontrar rival salta con un anillo y el sonido de partida encontrada, en error se pone gris. Respaldo sin retrato:
  la esfera de cuatro estrellas.
- **Menú principal: sin personaje nuevo.** Los cuatro de GT pedidos fallan el control (sus retratos están cortados por
  el marco) y no dibujo por código personajes con derechos (Goku/Vegeta/Gogeta SSJ4, Super 17) ni uso imágenes de
  internet. Los guías del juego (Gohan, Videl, Goten, Trunks) siguen como el juego los tiene. Alternativas en el
  informe final (renders 3D del modelo del propio juego desde la ISO del jugador; retratos DBZ completos).

### Sonidos nuevos del menú
- Sistema existente analizado: la música y los efectos del juego van por su propio mezclador (`snd_adx.c`) en el
  dispositivo SDL. Los sonidos nuevos usan **un stream SDL aparte** en el mismo dispositivo (como `a11y.c`), con su
  propio mezclador de 4 voces (`port/src/gs/menu_sfx.c`): no tocan la música, las voces ni el combate.
- 8 sonidos sintetizados en Python (`port/tbo/src/make_sfx.py`, `port/tbo/sfx/*.wav`, 48 kHz): mover, confirmar,
  volver, error/bloqueado, abrir, cerrar, barrido del haz (muy suave, −26 dBFS) y partida encontrada. Envolventes de
  coseno (sin clics), picos −6…−11 dBFS; anti-saturación: 45 ms entre repeticiones, «mover» y «barrido» se
  reinician en vez de apilarse, limitador suave (tanh) por encima de 0,8.
- F1 › Misc › Menús: «Sonidos del menú» (activados por defecto; desactivados = los del juego) y volumen 0–100 %
  (70 %), con una muestra al soltar el control.

### Menú principal del juego con la misma identidad (solo visual)
- `src/menu/menu_a.c`: con el estilo nuevo, el cielo se sustituye por el espacio animado (las nubes que se desplazan
  se ocultan), el haz de energía cruza los cuatro botones del cursor (posiciones leídas del propio clip del menú),
  línea dorada que respira bajo el elegido, luz de entrada, anillo al elegir modo y los sonidos nuevos. Opciones,
  textos PAL, voces, guías y lo que hace cada opción: sin cambios. Estilo clásico = exactamente como el juego.

### Fondo animado
- Tres capas dibujadas por código (`cz_bg_far`, `cz_bg_galaxy`, `cz_bg_planet`) con parallax bajo una deriva lenta
  de cámara; la galaxia gira muy despacio; partículas de ki que suben, estrellas que se encienden en segundos y un
  destello lento cada 14 s. Nada rápido ni brillante (sin estroboscopio). Común a los dos menús:
  `Ps_CosmicBackdrop` (`src/menu/port_screen.c`).
- F1 › Misc › Menús › «Fondo animado: Alto / Bajo / Desactivado» (`net_menu_bg`): Bajo = mitad de deriva y 8
  partículas; Desactivado = quieto. Independiente de «Efectos del menú» (`net_menu_fx`).

### Pruebas (este PC, renderer GPU; capturas del propio renderer)
- Interruptor: `BT3_STYLE_FLIP=n` (solo pruebas) alterna el estilo como F1 y escribe el archivo cada vez. Menú
  principal: 19 cambios en 40 s; online: 6; ambos estilos se ven bien en cada cambio, sin fallos. Reinicio con el
  archivo resultante (`net_menu_style=1`): arranca clásico. Archivo dañado (256 bytes aleatorios, `net_menu_style=xyz`,
  `=7`, `net_menu_bg=99`, `net_menu_fx=-3`, volumen −5): estilo nuevo, fondo Alto, sin fallos. Sin la clave: estilo
  nuevo.
- Rendimiento (trabajo medio por fotograma, presupuesto 16,7 ms; memoria estable al final = sin fugas):

  | Menú | Fondo | Media | > 33 ms | Memoria (fin) |
  |---|---|---|---|---|
  | Principal, clásico (antes) | — | 3,77 ms | 0 % | 414 MB |
  | Principal, nuevo | Alto | 3,54 ms | 0,20 % (3) | 455 MB |
  | Principal, nuevo | Bajo | 3,61 ms | 0 % | 487 MB |
  | Principal, nuevo | Desactivado | 3,41 ms | 0 % | 485 MB |
  | Online hub | Alto | 2,27 ms | 0,06 % (1) | 435 MB |
  | Online hub | Bajo | 2,14 ms | 0 % | 434 MB |
  | Online hub | Desactivado | 2,19 ms | 0 % | 435 MB |

  (recorrido del menú principal con 19 movimientos; los pocos > 33 ms son cargas de página, no animación.)
- Historia (modo 6), duelo (38) y entrenamiento (44): abren igual, sin errores.
- Netcode (dos copias, RTT 60 ms, jitter 10, pérdida 1 %): 70 s, `differ 0`, 0 bloqueos. Los menús no envían nada.
- Resoluciones: 1024×768, 1920×1080, 2560×1080 en el menú principal y el online: fondo a pantalla completa, textos sin
  tapar, Arale entera.
- Sonidos: «menu sounds: 8 of 8» cargados; el recorrido con pad del menú principal dispara «mover» 19 veces sin
  errores. Confirmar/volver/abrir/cerrar en el online: mismo camino de código, no recorridos con pad en esta fase.

### No probado
- Escuchar los sonidos con oídos humanos (solo medidos: picos, longitud, sin clics por construcción); mando físico;
  F1 pulsado a mano (el interruptor se probó con el mismo código que llama F1); Linux; dos PCs.

## Fase 5: selector de estilo y Estilo 2 «piedra» (2026-11-29)

### Selector
- **F1 › Misc › Menús › «Estilo del menú: Clásico / Estilo 1 (cósmico) / Estilo 2 (piedra)»**, también en las
  Opciones del menú online (cicla los tres). Se aplica al momento y se guarda. El ajuste `net_menu_style` conserva sus
  valores de antes: 0 Estilo 1, 1 Clásico, 2 Estilo 2; cualquier otro valor (o ninguno) = Estilo 1.
- El Estilo 2 es para el menú online; el menú principal con Estilo 2 se ve como con el Estilo 1 (espacio, haces,
  sonidos).

### Estilo 2 (según las imágenes de referencia)
- Las mismas páginas, el mismo código y la misma distribución del Estilo 1, con otras piezas: losas de piedra
  agrietada con contorno de tinta (`s2_panel`, `s2_slab`, `s2_slab_lock`), oro para lo elegido (`s2_gold`), rojo para
  borrar (`s2_red`), piedra clara agrietada para «Buscar partida» (`s2_stone`) y una barra de pizarra al pie con la
  línea de ayuda y los botones (`s2_bar`). Todas dibujadas por código (`port/tbo/src/cosmic_assets.html`, función
  `slab`); ninguna imagen de las referencias ni de internet.
- Cabecera del propio juego: sus nubes en las esquinas y su línea (IconWin, leídas de la ISO del jugador) y el título
  con las letras naranjas del juego (Ps_Heading), más grande; debajo «MÁS ALLÁ DEL OTRO MUNDO» en crema.
- Fondo: el espacio animado de la fase 4 (las referencias muestran una galaxia).
- Personajes (los únicos completos del control: `portrait_qc.py`): **Gohan Super Saiyan (18)** de cuerpo entero en el
  panel de información del hub, abajo a la derecha (los datos pasan a la izquierda, valor bajo su etiqueta, para que
  no los tape); **Kid Gohan (13)** en las demás páginas (nueva sala, unirse, búsqueda, sala). Los dos con las mismas
  reacciones distintas a cada movimiento del cursor que Arale y aura dorada. Goku (el de las referencias) no se usa:
  todos sus retratos salen cortados por el marco.
- Tarjeta del jugador: losa de pizarra con una franja del color elegido; iconos de las baldosas en gris azulado.
- 4:3: sin personaje en el hub (no hay sitio sin tapar textos).

### Arreglo de paso (Estilo 1)
- Las teclas casi cuadradas (teclado de «Unirse», casillas del código) mostraban una barra oscura vertical: el brillo
  y la propia píldora dibujaban su tramo central. Ahora una píldora casi cuadrada se dibuja solo con sus dos extremos
  (`Ps_PillPiece`) y sin el brillo de píldora.

### Pruebas (este PC)
- `BT3_STYLE_FLIP`: en el online 8 cambios en ciclo (Estilo 2 → Clásico → Estilo 1 → …), en el principal 24; sin
  fallos, cada estilo correcto en su captura.
- Rendimiento online, Estilo 2: hub 2,35 ms (fondo Alto) / 2,12 ms (Desactivado); recorrido 2,80 ms con 0,71 % de
  fotogramas > 33 ms (cargas de página), Estilo 1 en el mismo recorrido 2,58 ms y 0,75 %. Memoria estable.
- 1024×768, 1920×1080, 2560×1080: textos sin tapar; netcode (RTT 60, jitter 10, pérdida 1 %): `differ 0`, 0 bloqueos.
- No probado: a mano con mando, Linux.

## Fase 6: arreglos de los menús y barrera del mapa en alta calidad (2026-11-29)

### Arreglos
- **Óvalo oscuro al entrar al online**: era el velo del cambio de página (`Cz_FxDraw`), dibujado con la caja
  redondeada `cz_box` estirada a toda la ventana (se veía como un óvalo). Ahora es un rectángulo liso, y no hay
  velo al llegar desde el menú principal (ya funde a negro el juego).
- **Gohan SSJ oscuro**: tras 10 s sin respuesta del servidor de partidas el personaje pasaba al estado de error
  (gris y hundido) y se quedaba así. Ahora el gris es solo un momento tras un error real (más claro) y la falta de
  servidor solo se dice en el bocadillo.
- **Contorno negro** en Arale, Gohan SSJ y Kid Gohan: el retrato dibujado en negro ocho veces, desplazado un poco
  en cada dirección, bajo la figura (unos 3 px a 1080p, proporcional al tamaño).
- **Sonido de «ventisca» cada pocos segundos**: era `sweep.wav` (ruido filtrado) que sonaba con cada barrido del
  haz sobre el botón elegido. Quitado: el haz se ve, no se oye.
- Estilo 2: los chips de estado ya no quedan bajo la nube del juego; letras oscuras en la baldosa dorada.

### Barrera del mapa
Retirada despues a peticion del usuario, opciones y efecto (2026-11-29).

### Pruebas (este PC)
- Entrada al online desde el menú principal: fundido uniforme, sin óvalo. Netcode: `differ 0`, 0 bloqueos.

### Clasificatorio y clasificacion
Ya no estan bloqueados: ver `clasificatorio_pal.md`.

## v26 (2026-12-04): menos paradas en el camino, placas de los jugadores, cable o wifi

- **Camino del menú online:** se quitan «Torneo» (solo abría otra sala; el modo torneo sigue dentro de las reglas de
  la sala) y «Combate Tag Team» (no se implementa por ahora). Quedan 9 paradas más «Buscar partida»
  (`sCzStation` en `src/menu/port_tbo_cz_pages.h`; `MX_N` es su número).
- **Placas en el combate online** (`port/src/gs/net_plates_ui.cpp`, elegida una mezcla de las maquetas A y C de
  `pal_work/maquetas/v26_nombres_*.png`): abajo en el centro, una a cada lado de una pastilla con el ping como barras
  de ki (verde < 150 ms, amarillo < 250, rojo más). Cada placa: icono del perfil en un anillo del color de su lado,
  cinta inclinada naranja / azul, bandera, nombre (20 letras; se encoge y si hace falta se corta con «…») y si ese
  jugador juega por **cable** (tres cuadros unidos) o por **wifi** (arcos). No tapa nada: debajo de las barras va el
  panel de cambios del equipo (Clasificatorio 3 contra 3), arriba no hay sitio y en las esquinas de abajo salen
  «BOOST!» y el aviso del botón de ki; el ancho de cada placa deja libres esas esquinas. Medida por el alto de la
  imagen: igual en 4:3, 16:9, 21:9 y 32:9. Sustituye al nombre simple que se dibujaba bajo cada barra. Ajuste
  `net_plates` (0 la quita).
- **Cable o wifi** (`port/src/gs/net_link.c`): el adaptador de la ruta hacia internet (Windows: `GetBestInterface` +
  `GetAdaptersAddresses`, `iphlpapi.dll` abierta al pedirla; Linux: la ruta por defecto y `/sys/class/net`). Una VPN o
  un túnel delante: «no se sabe» (sin icono). Va en el byte 24 del nombre (`net_profile.c`); una copia anterior deja
  0, así que es compatible con la v25 (mismo `NET_VERSION` 8). `BT3_NET_LINK=cable|wifi|none` lo fuerza en pruebas.
- **Tarjetas de «LOS EQUIPOS / VS»** (`Sel_DrawReveal`, `src/menu/port_tbo_sel.h`): caben en su mitad de pantalla en
  cualquier forma (una fila, o dos cuando así son más grandes; reducidas solo si aun así no caben). Antes, con 5
  luchadores, se metían bajo el VS en 16:9 y se pisaban en 4:3.
- **Pruebas (este PC):** dos copias online en 1280×720 + 960×720, 1600×900 + 960×720 y 1680×720 (21:9) + 1920×540 (32:9,
  reglas de Clasificatorio): placas, banderas, iconos, cable / wifi y ping correctos; `differ 0` en las tres.
  **No probado:** la pantalla «LOS EQUIPOS» con la nueva colocación (la prueba automática no llega a ella), y la
  detección en un PC con wifi real (aquí se forzó con `BT3_NET_LINK`; el cable real dio «cable»).
