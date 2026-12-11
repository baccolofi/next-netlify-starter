# PULSO — drum re-trigger (uso personal / experimental)

Plugin de audio (VST3 / AU / Standalone, hecho con JUCE) que **detecta golpes en una pista de batería**
grabada o en vivo y **dispara samples** para reemplazar, reforzar o añadir capas, siguiendo la dinámica
del intérprete (acentos y ghost notes). También puede enviar los golpes como **MIDI**.

Es una implementación propia (código DSP y de interfaz escrito desde cero) inspirada en Retrig MP
Trigger de ISINDI. La **disposición y el estilo de la interfaz imitan a Retrig** a propósito (cabecera
con preset y LIVE / LINK / EXTRA / SAMPLES, tira con matriz + VEL CURVE + cajas azules, scope navy
y fila de 7 knobs dorados con medidores I/O), pero con nombre y logotipo propios. No contiene código,
imágenes ni assets del producto original. Es para uso personal: no lo distribuyas con esta interfaz.

![PULSO UI](docs/pulso-ui.png)

---

## Cómo funciona (arquitectura)

```
entrada ─► INPUT gain ─┬─────────────► línea de retardo (latencia) ──► DRY ─┐
                       │                                                    ├─► MIX ─► OUTPUT
                       └─► detector ─► golpe pendiente ─► decisión ─► voces ─► WET ┘
                            (HPF/LPF solo       (espera hasta que su    (FOCUS, LINK,
                             para detectar)      onset llega a la        velocity, ART,
                                                 salida)                 round robin)
```

1. **Detector** (`Source/dsp/Detector.h`)
   - La señal de detección pasa por **HPF (24 Hz–2 kHz)** y **LPF (1–20 kHz)** de 24 dB/oct. Estos filtros
     afectan *solo* a la detección, no al sonido.
   - **Test de transitorio**: la envolvente rápida tiene que superar el **THRESHOLD** *y* quedar 1.5× por
     encima de un *peak follower lento visto 2 ms en el pasado*. Un golpe nuevo salta por encima de lo
     que había un instante antes; la cola ruidosa de un snare o el *ringing* de un tom no. Por eso no
     hay retriggers aunque el HOLD sea corto.
   - **HOLD (8–250 ms)**: bloqueo después de cada golpe.
   - **Ventana de medición** después del onset, que da:
     - el **pico** del golpe, que se convierte en velocity;
     - el **color espectral** (energía < 160 Hz contra > 2.5 kHz), de 0 a 1. El bombo es oscuro (~0.05),
       el snare intermedio (~0.7) y el hi-hat brillante (~0.95).

2. **Look-ahead y alineación de fase.** La señal *dry* se retrasa en la latencia del plugin, que se
   reporta al DAW para que la compense. Cada golpe se decide justo cuando su onset llega a la salida,
   así el sample arranca **exactamente** donde empieza el golpe original. Los tests miden menos de 1 ms
   de error.
   - **LIVE**: unos 4.2 ms de latencia, con una ventana de medición corta. FOCUS y LINK están
     desactivados.
   - **STUDIO**: 60 ms de look-ahead, con ventana de 10 ms. Activa FOCUS y LINK.

3. **FOCUS** (solo en STUDIO): solo acepta golpes cuyo color cae dentro del rango elegido. Por ejemplo,
   en el micro del snare, el bleed de bombo y de hi-hat queda fuera. En el scope, los golpes aceptados
   se dibujan con su color y los rechazados como "F" roja discontinua.

4. **LINK** (solo en STUDIO): las instancias de PULSO dentro del mismo DAW se registran en un hub
   compartido y publican sus golpes en el timeline del host. Si el micro del bombo enlaza con la
   instancia "SNARE", un candidato se rechaza cuando el SNARE vio ese mismo instante (±3 ms) más de
   6 dB más fuerte en su propio micro. Los 60 ms de look-ahead dan tiempo a que las otras instancias
   procesen ese tramo. Si no están listas (transporte parado o bloques muy grandes), el botón muestra
   **LINK WAIT** y no se rechaza nada.

5. **Motor de samples** (`Source/dsp/SampleLibrary.cpp`, `PluginProcessor.cpp`)
   - **4 slots**, cada uno con una **matriz de 12 capas de velocity × 12 round robins**.
   - **Mapeo automático**:
     - Los archivos etiquetados (`Snare_v01_rr02.wav`, también `vel3`, `rr 2`) se colocan según su tag.
     - Los demás se **ordenan por volumen** y se reparten de suave a fuerte: AUTO V prioriza capas,
       AUTO R prioriza round robins.
   - **Selección de capa**:
     1. la velocity detectada se ajusta con LEVELING;
     2. luego pasa por la **VEL CURVE** del slot (curva S con *bend* y *sharpness*);
     3. con ese valor se elige una de las columnas activas (rango low/high y columnas incluidas).
   - Round robin: **CYCLE / RANDOM / NOREP**; reset **OFF / HOST** (al arrancar el transporte) **/
     TIMEOUT** (tras 1 s de silencio).
   - **TRIM** salta el silencio inicial de cada sample. Hay **pitch ±6 st** con interpolación Hermite,
     pan equal-power, mute/solo (mute gana) y 64 voces con *voice stealing*.
   - **LEVELING** acerca cada golpe a la media móvil de dinámica. **MIX** mezcla dry y replacement,
     **PHASE** invierte la polaridad del wet y **OUTPUT** va de −24 a +12 dB.

6. **Articulaciones**:
   - **ART OFF**: todos los slots suenan en capas.
   - **ART VEL**: zonas de velocity. Hay tres divisiones, cada zona dispara un slot, y se puede
     *mapear cada zona a todo el rango*.
   - **ART DAW**: el slot se elige con un parámetro automatizable.

7. **MIDI OUT**:
   - Envía una nota única o una nota por slot.
   - Configurable: canal, duración (1–200 ms) y fuente de velocity (dinámica de entrada o después del
     LEVELING).
   - Incluye **TEST NOTE**, **PANIC** y un interruptor **SAMPLE PLAYBACK** para usar solo el MIDI.

8. **Estado**:
   - Se guarda en la sesión del DAW: parámetros, matriz (solo referencias a archivos), máscaras de
     columnas, NAME y fuentes de LINK.
   - Un sample que falta conserva su celda con una **"?" roja**. Desde *SAMPLES → Locate missing
     files...* se busca por nombre dentro de una carpeta.

## Uso rápido

1. Inserta PULSO en la pista del micro de cerca (snare, bombo, tom...).
2. Pulsa **SAMPLES → Load files / folder**, o arrastra archivos o carpetas a la matriz.
3. Ajusta **INPUT** y luego **THRESHOLD** hasta que entren todos los golpes deseados, ghost notes
   incluidas.
4. Pon el **HOLD** más corto que no produzca dobles disparos.
5. Si entra bleed, pasa a **STUDIO** y activa **FOCUS**:
   - clic en el knob: on/off;
   - arrastrar: mover el rango;
   - rueda del ratón: ancho del rango.

   O ponle **NAME** a cada instancia (KICK, SNARE...) y usa **LINK**.
6. Ajusta la **VEL CURVE**:
   - arrastrar: mover el bend;
   - rueda: sharpness;
   - doble clic: reset.

   Luego **LEVELING** y **MIX**. Compara **PHASE** si mezclas dry y wet.

Gestos en la matriz:

| Gesto | Acción |
|---|---|
| clic | escuchar la celda |
| arrastrar | mover / intercambiar |
| Cmd/Ctrl + arrastrar | copiar |
| doble clic | desactivar celda |
| Alt + clic | vaciar slot |
| barra superior | rango de capas |
| tira de columnas | incluir / excluir capas |

Interfaz (de arriba abajo):

- **Cabecera**: preset (OPEN / SAVE / SAVE AS; `*` = cambios sin guardar), **LIVE** (en rojo = modo
  LIVE de 4,2 ms; apagado = STUDIO con look-ahead), **LINK**, **EXTRA** (ARTICULATION, MIDI OUT) y
  **SAMPLES**.
- **Tira**: matriz del slot (velocidad en columnas, round robin en filas), TRIM / ART / WAV n / V | R,
  botones de slot 1–4 (doble clic = mute), VEL CURVE ↔ mezclador del slot (flechas ^ v), y las cajas
  RR MODE, RR RESET, PHASE, LINK, HPF, LPF, WAVE (clic = escuchar) y NAME.
- **Scope**: onda de entrada, líneas de umbral, sombreado de HOLD y marcadores de golpe (en color de
  FOCUS si está activo; discontinuos si FOCUS o LINK los rechazaron). `×N` = zoom, conector = MIDI.
- **Knobs**: INPUT, THRESHOLD, FOCUS, HOLD, LEVELING, MIX, OUTPUT y medidores I / O.

El botón **?** (abajo a la izquierda) activa los tooltips de cada control.

## Compilar

Requisitos: CMake 3.22+ y un compilador C++17. JUCE 8.0.4 se descarga automáticamente; también se puede
usar una copia local con `-DJUCE_DIR=/ruta/JUCE`.

```bash
cd pulso
# macOS (VST3 + AU + Standalone, universal)
cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release

# Windows (VST3 + Standalone)
cmake -B build
cmake --build build --config Release

# Linux
sudo apt install libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libfreetype-dev libfontconfig1-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
```

Los plugins quedan en `build/Pulso_artefacts/Release/{VST3,AU,Standalone}`. Cópialos a:

- **macOS**: `~/Library/Audio/Plug-Ins/VST3` y `~/Library/Audio/Plug-Ins/Components`. Como no están
  firmados, ejecuta `xattr -cr "Pulso Trigger.vst3" "Pulso Trigger.component"` antes de abrir el DAW.
- **Windows**: `C:\Program Files\Common Files\VST3`.

**Binarios sin compilar:** el workflow `.github/workflows/pulso.yml` compila macOS, Windows y Linux en
GitHub Actions, ejecuta los tests y sube los plugins como *artifacts* del run.

## Tests

`PulsoTests` es un arnés offline. Genera baterías sintéticas (snare con ruido, bombo, hats, tom
resonante, bleed entre micros) y comprueba:

- 14/14 golpes detectados, con ghost notes a −26 dB y un redoble a 70 ms, todos con menos de 1 ms de
  error de onset;
- un tom resonante: 5 golpes dan 5 triggers;
- colores FOCUS: bombo < snare < hat;
- matriz por tags, TRIM, latencias LIVE y STUDIO reportadas, alineación de fase del replacement,
  MIDI OUT con velocities que siguen la dinámica;
- FOCUS en STUDIO (solo bombos) y bypass en LIVE;
- LINK entre dos instancias: de 12 triggers con bleed a 8 bombos reales, procesando en orden alterno;
- guardar y restaurar el estado, sample perdido y LOCATE.

```bash
./build/PulsoTests_artefacts/Release/PulsoTests                  # tests
./build/PulsoTests_artefacts/Release/PulsoTests --snapshot ui.png # captura de la UI
```

## Ideas para seguir (no implementado aún)

- Instrumentos multi-micrófono con mixer interno, salidas directas al DAW e inserts (EQ, compresor,
  saturador).
- Articulación por MIDI y teclado del ordenador, y editor de zonas de articulación grabables.
- Matriz CHOKE (que un hi-hat cerrado corte al abierto).
- MIDI Capture: exportar los golpes detectados a un archivo `.mid` arrastrable.
- Presets propios (por ahora los guarda el DAW) y navegador de samples integrado con BIN.
