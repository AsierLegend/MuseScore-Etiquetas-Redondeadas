# ![MuseScore Studio](share/icons/musescore_logo_full.png)

[![License: GPL v3](https://img.shields.io/badge/License-GPL%20v3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0.en.html)

**MuseScoreRE** — Fork experimental de **MuseScore Studio 4.7.2** con etiquetas de notas redondeadas (Solfeo fijo y Notación inglesa), predictor automático de acordes y Piano Roll en cascada nativo.

[Español](#español) · [English](#english) · [Descargas / Releases](https://github.com/AsierLegend/MuseScoreRE/releases)

---

## Español

Basado en **MuseScore Studio 4.7.2** y en el fork original de **[JohannJEG/MuseScore](https://github.com/JohannJEG/MuseScore)** (tag `v4.7.2-solfege-rsquare-test1`, commit `9a216d4135678ada77d17d7d264480fb7e88b1a8`).  
El estilo visual de las etiquetas (fondo sólido/contorno redondeado, tipografía geométrica en negrita y sílabas completas muy legibles dentro de cada cabeza de nota) está **inspirado en la estética utilizada en los cursos online de piano de [Musihacks](https://www.musihacks.com/aprende-a-tocar-el-piano)** de **Jaime Altozano**.  
*(Proyecto independiente de código abierto sin afiliación oficial con Musihacks ni con MuseScore; mantiene íntegra la licencia original **GNU GPL v3.0**, `LICENSE.txt`.)*

### 🎵 Etiquetas redondeadas (Solfeo fijo y Notación inglesa)

![Demo Etiquetas redondeadas](etiquetas-redondeadas-demo.gif)

- **Tipografía integrada**: `Poppins Bold` embebida directamente (`fonts/solfege_candidates/Poppins-Bold.ttf`).
- **Métricas uniformes y anchura adaptativa**: mismo tamaño de fuente y centrado óptico vertical en todas las sílabas (`do`, `re`, `mi`, `fa`, `sol`, `la`, `si`) y letras (`A`, `B`, `C`, `D`, `E`, `F`, `G`), con la caja adaptándose al ancho real de cada texto y altura exacta de `1.00 sp` para que las terceras apiladas queden a ras sin huecos.
- **Blancas y negras coherentes**: las notas negras se dibujan solo rellenas y las blancas/redondas con trazo interior para compartir exactamente las mismas dimensiones exteriores.
- **Alteraciones, plicas y acordes corregidos**:
  - Separación exacta de sostenidos, bemoles y becuadros en `AccidentalsLayout`.
  - Alineación de notas en acordes y segundas ancladas correctamente a la plica (`ChordLayout` / `StemLayout`).
  - Líneas adicionales simétricas y de longitud uniforme a lo largo de toda la pila de un acorde.
- **Notación inglesa (`A, B, C, D, E, F, G`)**: esquema nativo `HEAD_PITCHNAME_ROUNDED_SQUARE` (`pitchname-rounded-square`) con la misma geometría que el solfeo fijo.
- **Compatibilidad conservada**: el identificador XML `"solfege-fixed-full-rounded-square"` y el enum `HEAD_SOLFEGE_FIXED_FULL_ROUNDED_SQUARE` se mantienen intactos.

### 🎹 Acordes automáticos

![Demo Acordes automáticos](acordes-automaticos-demo.gif)

Predictor armónico nativo (`ChordPredictor`) que inserta símbolos de acorde `Harmony` encima del pentagrama superior (`staff 0`):
- **Análisis por compás completo y por mitades**: detecta cuando un compás entero es un único acorde arpegiado (evitando falsos cambios como `Mim → Do` en un `Do/Mi` arpegiado) y solo divide el compás cuando hay un cambio armónico real.
- **Filtro de octavas y pasajes sin armonía**: exige al menos 3 clases de altura distintas para evitar inventar acordes (`sus2`, etc.) sobre octavas ascendentes o descendentes.
- **Tipografía y nomenclatura coherentes**: usa **`Poppins Bold`** con glifos tipográficos `♯` / `♭` y detecta automáticamente si están activas las etiquetas de **Solfeo** (`Si♭7/Fa`) o **Notación inglesa** (`B♭7/F`), respetando siempre la armadura.
- **Alineación exacta y silenciosa**: se ancla al `tick` real de inicio del acorde (alineación izquierda) y desactiva la reproducción automática de piano (`Pid::PLAY = false`) para respetar el instrumento de la partitura.
- **Inversiones y ritmos *oom-pah***: muestra `/Bajo` cuando el bajo en tiempo fuerte es 3ª, 5ª o 7ª, arrastra suavemente el bajo del tiempo 1 en tiempos débiles y limpia duplicados con un solo paso de Undo/Redo (`Ctrl+Z`).

### 🎶 Piano Roll en cascada

![Demo Piano Roll](piano-roll-demo.gif)

Panel nativo acoplable (`Ver → Piano Roll (cascada)`) renderizado en C++ (`QuickPaintedView` a ~60 FPS) e integrado con el tema claro y oscuro de MuseScore 4:
- **Sincronización real con la partitura**: usa `score->repeatList()` para soportar repeticiones, cambios de tempo, ligaduras de prolongación fusionadas en una sola barra continua y notas de adorno (*grace notes*).
- **Seguimiento en reproducción y en pausa**: las teclas del teclado inferior se iluminan tanto al reproducir como al seleccionar notas manualmente; hacer clic o arrastrar en la cascada salta al instante exacto de la partitura.
- **Separación de manos y controles compactos**: botones **`Izq.`** / **`Der.`** con colores diferenciados, selector de etiquetas (**`Ocultar`** por defecto, **`Auto`**, **`Solfeo`**, **`Inglés`**) con símbolos tipográficos **`♯` / `♭`** (`Poppins Bold` + `Leland Text`), rango **`Auto`** / **`88 teclas`** y deslizador de **`Anticipación`** (`1.0–5.0 s`).
- **Zoom y desplazamiento horizontal**: rueda del ratón (`Ctrl` + rueda o rueda directa) para hacer zoom (`0.6x–2.5x`) anclado al cursor, `Shift` + rueda / scroll lateral / arrastrar el teclado para desplazarse horizontalmente, y botón `%` para restablecer la vista.
- **Acoplamiento flexible y barra adaptativa**: acoplable debajo o encima de la partitura (respetando la barra lateral de `Palettes / Layout / Properties`), en lateral o como ventana flotante independiente; la barra superior usa `Flow` para no desbordarse en ventanas estrechas.

### 🚀 Descargas

Desde la página de **[Releases](https://github.com/AsierLegend/MuseScoreRE/releases)**:
- **Windows x64 (`.zip` portable)**: descarga el `.zip`, extráelo y ejecuta `Abrir_MuseScore.bat`.
- **Parche de código fuente (`.patch`)**: diff sobre el commit base `9a216d41` de `JohannJEG/MuseScore`.

### 📖 Uso rápido

- **Ver → Piano Roll (cascada)**: abre o cierra el panel del Piano Roll nativo. *(Para ocultar `Palettes / Layout / Properties` y usar todo el ancho, pulsa `F9`, `F7`, `F8` o desmárcalos en `Ver`.)*
- **Herramientas → Etiquetas redondeadas** (toda la partitura en un solo paso, con Undo/Redo):
  - **Solfeo fijo (do, re, mi, fa, sol, la, si)**
  - **Notación inglesa (A, B, C, D, E, F, G)**
  - **Cabezas de nota normales**
- **Herramientas → Acordes automáticos** (selección o toda la partitura, con Undo/Redo):
  - **Predecir acordes**
  - **Borrar acordes**

También disponible por pentagrama en **Propiedades del pentagrama/parte → Propiedades avanzadas de estilo… → Esquema de cabeza de nota**.

> **Aviso:** Compilación experimental no oficial. Windows puede mostrar un aviso de SmartScreen porque el ejecutable no está firmado. Haz copia de seguridad de tus partituras antes de probar builds experimentales.

---

## English

**MuseScoreRE** is an experimental fork of **MuseScore Studio 4.7.2**, built upon **[JohannJEG/MuseScore](https://github.com/JohannJEG/MuseScore)** (tag `v4.7.2-solfege-rsquare-test1`, commit `9a216d4135678ada77d17d7d264480fb7e88b1a8`).  
The rounded label aesthetic (solid/outlined rounded boxes, bold geometric sans-serif font, and full readable syllables inside each notehead) is **inspired by the visual style used in [Musihacks](https://www.musihacks.com/aprende-a-tocar-el-piano)** online piano courses by **Jaime Altozano**.  
*(Independent open-source project with no official affiliation with Musihacks or MuseScore. Licensed under **GNU GPL v3.0**, `LICENSE.txt`.)*

### Key Features

- **Rounded notehead labels (Fixed-do Solfège & English `A–G`)**:
  - Embedded **Poppins Bold** font with uniform font size, adaptive box width, consistent `1.00 sp` outer height for gap-free stacked thirds, and matching dimensions for solid and hollow noteheads.
  - Corrected accidental spacing, stem/chord alignment, and uniform ledger-line length across chord stacks.
  - Native English pitch-name scheme (`pitchname-rounded-square`) while preserving full XML/enum compatibility with `solfege-fixed-full-rounded-square`.
- **Automatic chord predictor (`ChordPredictor`)**:
  - Inserts native `Harmony` symbols above the top staff (`staff 0`) in **Poppins Bold** with typographic `♯` / `♭` glyphs, auto-matching **Solfège** or **English** spelling and respecting the key signature.
  - Whole-bar arpeggio detection, octave-passage filtering, inversion slash-bass handling, *oom-pah* bass carry-over, exact onset alignment, and silent playback (`Pid::PLAY = false`).
- **Native Falling-Notes Piano Roll (`View → Piano Roll (cascada)`)**:
  - Lightweight C++ `QuickPaintedView` (~60 FPS) styled to match MuseScore 4's native light and dark themes.
  - Full `score->repeatList()` sync (repeats, tempo changes, merged tied notes, grace notes), live playback & paused selection highlighting, and click/drag seeking.
  - Left/Right hand toggles (`Izq.` / `Der.`), label selector (`Hidden` by default, `Auto`, `Solfège`, `English` with crisp `♯`/`♭` via `Poppins Bold` + `Leland Text`), `Auto` / `88 keys` range toggle, `1.0–5.0 s` lookahead slider, cursor-anchored horizontal zoom (`0.6x–2.5x`) + scrolling, and flexible docking (below/above the score, side-by-side, or floating).

### Downloads

From the **[Releases](https://github.com/AsierLegend/MuseScoreRE/releases)** page:
- **Windows x64 (portable `.zip`)**: extract and run `Abrir_MuseScore.bat`.
- **Source patch (`.patch`)**: diff against `JohannJEG/MuseScore` commit `9a216d41`.

### Quick Usage

- **View → Piano Roll (cascada)**: toggle the native Piano Roll panel (`F9`, `F7`, `F8` hide the left sidebars for full-width layout).
- **Tools → Etiquetas redondeadas**: apply Fixed-do Solfège, English `A–G`, or normal noteheads to the entire score in one Undo/Redo step.
- **Tools → Acordes automáticos**: predict or clear chord symbols for the selection or whole score in one Undo/Redo step.
- Per-staff setup is also available under **Staff/Part Properties → Advanced style properties… → Notehead scheme**.

> **Notice:** Unofficial experimental build. Windows SmartScreen may warn because the executable is unsigned. Back up important scores before testing.

---

## Building & License

- **Repository**: `git clone https://github.com/AsierLegend/MuseScoreRE.git`
- **Build guide**: follow the official [MuseScore Developer Environment Wiki](https://github.com/musescore/MuseScore/wiki/Set-up-developer-environment) (Qt 6.10.2, CMake, Ninja, MSVC on Windows).
- **License**: **GNU GPL v3.0** — see [LICENSE.txt](LICENSE.txt).
- **Issues / feedback**: report bugs related to MuseScoreRE features in this repository's Issues.
