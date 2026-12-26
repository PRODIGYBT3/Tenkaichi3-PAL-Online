# Tenkaichi3 PAL Online

Versión **modificada y no oficial** de [Tenkaichi3Decomp](https://github.com/z3xox/Tenkaichi3Decomp), de z3xox y sus
colaboradores: el port nativo para PC de *Dragon Ball Z: Budokai Tenkaichi 3*. Esta versión está pensada para el
**disco europeo (PAL, SLES-54945)** y para jugar en línea con amigos.

> Este proyecto **no incluye el juego ni ningún dato suyo**. Necesitas tu propia copia legal del disco europeo: el
> instalador lee los datos de tu imagen `.iso` y se quedan en tu PC.
> No está afiliado ni respaldado por los autores del proyecto original ni por los dueños de los derechos del juego.
> No informes a z3xox de fallos de esta versión: ábrelos aquí.

## Instalar

1. Descarga `Tenkaichi3Decomp-windows-x64.zip` de la [última versión](../../releases/latest) y descomprímelo en una carpeta tuya
   (no en «Archivos de programa»).
2. Abre `Tenkaichi3Decomp-setup.exe` y arrastra a la ventana la imagen `.iso` de tu disco europeo, o búscala. Te dice al momento si
   es el disco original. Hacen falta unos 4 GB.
3. Pulsa **Instalar** y, al terminar, **Jugar**. Después, abre `Tenkaichi3Decomp.exe`.

Necesitas Windows 10 u 11 de 64 bits y una tarjeta gráfica con Vulkan (si no lo tiene, prueba con OpenGL).

**F1** abre los ajustes.

## Actualizaciones automáticas

Al empezar, el juego mira si aquí hay una versión nueva. Si la hay, la descarga en segundo plano, comprueba su firma y te
pregunta si quieres reiniciar para instalarla. No reinicia por su cuenta ni en mitad de una partida en línea, y no toca tus
partidas guardadas, tu cuenta, tus ajustes, tu música ni tus texturas. Si la descarga se corta, sigue desde donde quedó.

En F1 > Otros, **Buscar actualizaciones** mira en ese momento si hay una versión nueva y enseña cómo va; si algo falla, dice qué.

Si tienes una versión anterior a la primera publicada aquí, instala esta a mano una vez: copia los archivos nuevos encima de los
antiguos.

## Qué añade esta versión

- Disco europeo, con sus idiomas.
- Menús en línea nuevos, en español, inglés y portugués, con varios estilos.
- Salas con código, equipos, torneos, repeticiones, amigos y partida rápida.
- **Clasificatorias** al mejor de tres con puntos (el servicio está en [`port/ranked`](port/ranked)).
- Selección de personaje nueva, con buscador y **equipos guardados** (L3): hasta diez, con sus formas, trajes y objetos.
- **Botones de combate nuevos**: los avisos para potenciar un poder, pulsar rápido y girar la palanca en los choques. Se pueden dejar los originales en F1 > HUDS.
- Tu propia música y texturas de PCSX2 o Dolphin.

Para jugar en línea, todos necesitan la misma versión.

El servicio de clasificatorias recibe el nombre y la contraseña que elijas al crear la cuenta, tus resultados y la dirección
con la que te conectas con tu rival. Usa una contraseña que no uses en otro sitio.

## Compilar

`port/tools/pal/build_windows.sh`, en MSYS2 CLANG64. La documentación técnica está en [`docs/port`](docs/port) y el texto del
proyecto original en [`docs/port/README_original.md`](docs/port/README_original.md).

## Licencia y créditos

El código del port está bajo la [GNU AGPL, versión 3](LICENSE); el anterior al cambio de licencia, también bajo
[MIT](LICENSE-MIT). El código fuente de cada versión publicada es el de su etiqueta en este repositorio. El código de `src/` e `include/`
viene de la descompilación y pertenece a los dueños del juego.

- El port: **z3xox** y sus colaboradores.
- El renderizador OpenGL y los escenarios y canciones añadidos: **RexxColder**.
- Las imágenes: sus autores están en [`port/tbo/ui/CREDITS.md`](port/tbo/ui/CREDITS.md).

---

**English.** An unofficial, modified version of [Tenkaichi3Decomp](https://github.com/z3xox/Tenkaichi3Decomp) made for the European
disc (SLES-54945) and for playing online with friends. It contains no game data: you need your own disc image. It updates itself from this
repository's releases, and asks before it restarts. Licensed under the AGPL-3.0, as the original.
