# ![MuseScore Studio](share/icons/musescore_logo_full.png)

Music notation and composition software

[![License: GPL v3](https://img.shields.io/badge/License-GPL%20v3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0.en.html)
[![Coverage](https://s3.us-east-1.amazonaws.com/extensions.musescore.org/test/code_coverage/coverage_badge.svg?)](https://github.com/musescore/MuseScore/actions/workflows/check_unit_tests.yml)

MuseScore Studio is an open source and free music notation software. For support, contribution, and bug reports visit MuseScore.org. Fork and make pull requests!

---

# 🎵 MuseScoreRE — Etiquetas redondeadas, Acordes automáticos y Piano Roll

![Demo](etiquetas-redondeadas-demo.gif)

**MuseScoreRE** es un fork experimental basado en **MuseScore Studio 4.7.2** y en el fork original de **[JohannJEG/MuseScore](https://github.com/JohannJEG/MuseScore)** (tag `v4.7.2-solfege-rsquare-test1`, commit `9a216d4135678ada77d17d7d264480fb7e88b1a8`).  
El estilo visual de las etiquetas (fondo sólido/contorno redondeado, tipografía geométrica en negrita y sílabas completas muy legibles dentro de cada cabeza de nota) está **inspirado en la estética utilizada en los cursos online de piano de [Musihacks](https://www.musihacks.com/aprende-a-tocar-el-piano)** de **Jaime Altozano**.  
*(Proyecto independiente de código abierto sin afiliación oficial con Musihacks ni con MuseScore; mantiene íntegra la licencia original **GNU GPL v3.0**, `LICENSE.txt`.)*

## Mejoras añadidas en este repositorio

- **Tipografía integrada**: `Poppins Bold` embebida directamente (`fonts/solfege_candidates/Poppins-Bold.ttf`).
- **Métricas uniformes y anchura adaptativa**: mismo tamaño de fuente y centrado óptico vertical en todas las sílabas (`do`, `re`, `mi`, `fa`, `sol`, `la`, `si`) y letras (`A`, `B`, `C`, `D`, `E`, `F`, `G`), con la caja adaptándose al ancho real de cada texto y altura exacta de `1.00 sp` para que las terceras apiladas queden a ras sin huecos.
- **Blancas y negras coherentes**: las notas negras se dibujan solo rellenas y las blancas/redondas con trazo interior para compartir exactamente las mismas dimensiones exteriores.
- **Alteraciones, plicas y acordes corregidos**:
  - Separación exacta de sostenidos, bemoles y becuadros en `AccidentalsLayout`.
  - Alineación de notas en acordes y segundas ancladas correctamente a la plica (`ChordLayout` / `StemLayout`).
  - Líneas adicionales simétricas y de longitud uniforme a lo largo de toda la pila de un acorde.
- **Notación inglesa (`A, B, C, D, E, F, G`)**: nuevo esquema nativo `HEAD_PITCHNAME_ROUNDED_SQUARE` (`pitchname-rounded-square`) que comparte exactamente la misma geometría que el solfeo fijo.
- **Compatibilidad conservada**: el identificador XML `"solfege-fixed-full-rounded-square"` y el enum `HEAD_SOLFEGE_FIXED_FULL_ROUNDED_SQUARE` se mantienen intactos.

## Acordes automáticos *(nuevo en beta.2)*

![Demo Acordes automáticos](acordes-automaticos-demo.gif)

Predictor armónico nativo (`ChordPredictor`) que inserta símbolos de acorde `Harmony` encima del pentagrama superior (`staff 0`), con:
- **Análisis por compás completo y por mitades**: detecta cuando un compás entero es un único acorde arpegiado (evitando falsos cambios como `Mim → Do` en un `Do/Mi` arpegiado) y solo divide el compás cuando hay un cambio armónico real.
- **Filtro de octavas y pasajes sin armonía**: exige al menos 3 clases de altura distintas para evitar inventar acordes (`sus2`, etc.) sobre octavas ascendentes o descendentes.
- **Tipografía y nomenclatura coherentes**: usa **`Poppins Bold`** con glifos tipográficos `♯` / `♭` y detecta automáticamente si están activas las etiquetas de **Solfeo** (`Si♭7/Fa`) o **Notación inglesa** (`B♭7/F`), respetando siempre la armadura.
- **Alineación exacta y silenciosa**: se ancla al `tick` real de inicio del acorde (alineación izquierda) y desactiva la reproducción automática de piano (`Pid::PLAY = false`) para respetar el instrumento de la partitura.
- **Soporte de inversiones y ritmos *oom-pah***: muestra `/Bajo` cuando el bajo en tiempo fuerte es 3ª, 5ª o 7ª, arrastra suavemente el bajo del tiempo 1 en tiempos débiles y limpia duplicados con un solo paso de Undo/Redo (`Ctrl+Z`).

## Piano Roll en cascada *(nuevo en beta.3)*

![Demo Piano Roll](piano-roll-demo.gif)

Panel nativo acoplable (`Ver → Piano Roll (cascada)`) renderizado en C++ (`QuickPaintedView` a ~60 FPS) e integrado con el tema claro y oscuro de MuseScore 4:
- **Sincronización real con la partitura**: usa `score->repeatList()` para soportar repeticiones, cambios de tempo, ligaduras de prolongación fusionadas en una sola barra continua y notas de adorno (*grace notes*).
- **Seguimiento en reproducción y en pausa**: las teclas del teclado inferior se iluminan tanto al reproducir como al seleccionar notas manualmente; además, hacer clic o arrastrar en la cascada salta al instante exacto de la partitura.
- **Separación de manos y controles compactos**: botones **`Izq.`** / **`Der.`** (con colores diferenciados), selector de etiquetas (**`Ocultar`** por defecto, **`Auto`**, **`Solfeo`**, **`Inglés`**) con símbolos tipográficos **`♯` / `♭`** (`Poppins Bold` + `Leland Text`), rango **`Auto`** / **`88 teclas`** y deslizador de **`Anticipación`** (`1.0–5.0 s`).
- **Zoom y desplazamiento horizontal**: rueda del ratón (`Ctrl` + rueda o rueda directa) para hacer zoom (`0.6x–2.5x`) anclado al cursor, `Shift` + rueda / scroll lateral / arrastrar el teclado para desplazarse horizontalmente, y botón `%` para restablecer la vista.
- **Acoplamiento flexible y barra adaptativa**: acoplable debajo o encima de la partitura (respetando la barra lateral de `Palettes / Layout / Properties`), en lateral o como ventana flotante independiente; la barra superior usa `Flow` para no desbordarse en ventanas estrechas.

## Uso rápido

Desde el menú superior:

- **Ver → Piano Roll (cascada)**: abre o cierra el panel del Piano Roll nativo.
- **Herramientas → Etiquetas redondeadas** (toda la partitura en un solo paso, con Undo/Redo):
  - **Solfeo fijo (do, re, mi, fa, sol, la, si)**
  - **Notación inglesa (A, B, C, D, E, F, G)**
  - **Cabezas de nota normales**
- **Herramientas → Acordes automáticos** (selección o toda la partitura, con Undo/Redo):
  - **Predecir acordes**
  - **Borrar acordes**

También disponible por pentagrama en **Propiedades del pentagrama/parte → Propiedades avanzadas de estilo… → Esquema de cabeza de nota**.

> **Nota / Aviso:** Compilación experimental no oficial basada en código abierto de MuseScore Studio (GPL v3.0).

---

# 🛠️ Solfeo Fijo (Cuadrado Semiredondeado) / Fixed Do Solfege (Rounded Square)

## Español

Fork experimental de MuseScore Studio 4.7.2.

Añade una nueva variante de solfeo fijo con:

- Cabezas de nota cuadradas semi redondeadas
- Nombres completos de las notas dentro de las figuras
  (por ejemplo: “Sol” en vez de “So”)

Diseñado para pruebas de lectura musical y entornos educativos.

### 🚀 Descargas

- **Windows:** Descarga el `.zip`, extráelo y ejecuta la aplicación.
- **Linux:** Descarga el `.AppImage`, dale permisos (`chmod +x`) y ejecútalo.

### 📖 Uso

1. Selecciona las notas.
2. Abre **Propiedades → Notación → Nota**.
3. En **Cabeza → Mostrar más → Tipo cabeza de nota**, selecciona:
   - **Solfeo fijo do (Sílabas completas, cuadrado redondeado)**

### ⚠️ Aviso

- Compilación experimental no oficial.
- Windows puede mostrar una advertencia SmartScreen porque el ejecutable no está firmado.
- Haz respaldos antes de usar builds experimentales.

---

## English

Experimental fork of MuseScore Studio 4.7.2.

Adds a new fixed-do solfege variant featuring:

- Rounded-square noteheads
- Full note names inside noteheads
  (for example: “Sol” instead of “So”)

Designed for music-reading experiments and educational environments.

### 🚀 Downloads

- **Windows:** Download the `.zip`, extract it, and run the application.
- **Linux:** Download the `.AppImage`, make it executable (`chmod +x`) and run it.

### 📖 Usage

1. Select the notes.
2. Open **Properties → Notation → Note**.
3. Under **Head → Show more → Notehead type**, select:
   - **Solfège fixed do (Full syllables, rounded square)**

### ⚠️ Notice

- Unofficial experimental build.
- Windows may show a SmartScreen warning because the executable is unsigned.
- Back up important scores before testing experimental builds.

---

## Features

- WYSIWYG design, notes are entered on a "virtual notepaper"
- TrueType font(s) for printing & display allows for high quality scaling to all sizes
- Easy & fast note entry
- Many editing functions
- MusicXML import/export
- MIDI (SMF) import/export
- MEI import/export
- MuseData import
- MIDI input for note entry
- Integrated sequencer and software synthesizer to play the score
- Print or create PDF files

## More info

- [MuseScore Homepage](https://musescore.org)
- [MuseScore Git workflow instructions](https://musescore.org/en/developers-handbook/git-workflow)
- [How to compile MuseScore?](https://github.com/musescore/MuseScore/wiki/Set-up-developer-environment)

## License

MuseScore Studio is licensed under GPL version 3.0. See [license file](https://github.com/musescore/MuseScore/blob/master/LICENSE.txt) in the same directory.

## Packages

See [Code Structure on Wiki](https://github.com/musescore/MuseScore/wiki/CodeStructure)

## Building

**Read the [Compilation section](https://github.com/musescore/MuseScore/wiki/Set-up-developer-environment) of the [MuseScore Wiki](https://github.com/musescore/MuseScore/wiki) for a complete build walkthrough and a list of dependencies.**

### Getting sources

If using git to download repo of entire code history, type:

    git clone https://github.com/musescore/MuseScore.git
    cd MuseScore

Otherwise, you can just download the latest source release tarball from the [Releases page](https://github.com/musescore/MuseScore/releases), and then from your download directory type:

    tar xzf MuseScore-x.x.x.tar.gz
    cd MuseScore-x.x.x

### Release Build

To compile MuseScore Studio for release, type:

    cmake -P build.cmake -DCMAKE_BUILD_TYPE=Release

If something goes wrong, append the word "clean" to the above command to delete the build subdirectory:

    cmake -P build.cmake -DCMAKE_BUILD_TYPE=Release clean

Then try running the first command again.

### Running

To start MuseScore Studio, type:

    cmake -P build.cmake -DCMAKE_BUILD_TYPE=Release run

Or run the compiled executable directly.

### Debug Build

A debug version can be built and run by replacing `-DCMAKE_BUILD_TYPE=Release`
with `-DCMAKE_BUILD_TYPE=Debug` in the above commands.

If you omit the `-DCMAKE_BUILD_TYPE` option entirely then `RelWithDebInfo` is
used by default, as it provides a useful compromise between Release and Debug.

### Testing

See the [Unit tests section](https://github.com/musescore/MuseScore/wiki/Unit-tests) of the [MuseScore Wiki](https://github.com/musescore/MuseScore/wiki) for instructions on how to run the test suite.

### Code Formatting

Run `./hooks/install.sh` to install a pre-commit hook that will format your staged files. Requires that you install `uncrustify`.

If you have problems, please report them. To uninstall, run `./hooks/uninstall.sh`.
