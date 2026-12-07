# uChain — Vocal chain para Trap · Plug · Detroit · West Coast

Plugin VST3 (y AU en Mac) para FL Studio que monta una cadena vocal profesional completa en un solo slot, pensada para que **un micro barato suene lo más pro posible**.

![uChain](docs/uchain-trap.png)

## Qué hace (cadena de señal)

```
Entrada → HPF 24 dB/oct → Gate automático → Auto Gain → Corte de barro y "caja"
       → EQ dinámico anti-dureza (3 kHz) → Compresor FET → Compresor Opto
       → EQ de cuerpo / presencia / aire → De-esser
       → Saturación + Exciter (oversampling 2x) → Doubler estéreo
       → Delay sincronizado (con ducking) + Reverb FDN (con ducking)
       → Mix → Output → Limitador look-ahead (-1 dBFS)
```

Cada **estilo** cambia todas las frecuencias, ratios, tiempos y el tipo de saturación:

| Estilo | Carácter | Saturación | Delay (Auto) | Reverb |
|---|---|---|---|---|
| **Trap** | Brillante, pegado, con aire | Cinta | 1/4 ping-pong | Plate 1,3 s |
| **Plug** | Suave, muy aireado y ancho | Cinta suave | 1/8 con puntillo | Larga 2,2 s |
| **Detroit** | Agresivo, al frente, seco, mordida en 3 kHz | Grit | Slapback 95 ms | Room 0,7 s |
| **West Coast** | Limpio, cálido, con pegada | Válvula | 1/8 ping-pong | Plate 1 s |

## Controles

| Knob | Qué hace |
|---|---|
| **MIC RESCUE** | Arregla lo típico de un micro malo: graves sucios, caja de 300-700 Hz y dureza en 3 kHz. Cuanto peor el micro, más alto. |
| **GATE** | Quita el ruido de fondo entre frases. **Mide el ruido de tu habitación solo**, no hay que poner umbral. |
| **DE-ESS** | Doma las eses. Va después del brillo, así pilla también las eses que realza el AIR. |
| **PUNCH** | Compresión en dos etapas (FET rápido + opto). |
| **WARMTH** | Saturación analógica + cuerpo en graves. |
| **AIR** | Brillo + exciter que **recrea los agudos que tu micro no capta**. |
| **WIDTH** | Doblaje estéreo (los graves siguen en mono). |
| **DELAY / REVERB** | Sincronizados al tempo de FL. Con *ducking*: suben en los huecos y no tapan la voz. |
| **INPUT / OUTPUT / MIX** | Ganancias y mezcla seco/procesado (bajar MIX = compresión en paralelo). |
| **AUTO GAIN** | Iguala el nivel de entrada: la cadena suena igual grabes fuerte o flojo. |
| **LIMIT** | Limitador final: nunca pasa de -1 dBFS. |

Incluye 10 presets (Trap Lead / Ad-libs, Plug Lead / Dreamy, Detroit Aggressive / Hard Double, West Coast Clean / Bounce, Bad Mic Rescue (USB), Phone/Headset Rescue). Doble clic en un knob lo devuelve a su valor por defecto.

---

## Conseguir el plugin compilado

### Opción A — GitHub te lo compila (no instalas nada)

1. Crea una cuenta en github.com (gratis) y un repositorio nuevo (**New repository**, puede ser privado).
2. En el repo: **Add file → Upload files** y arrastra **todo el contenido** de esta carpeta (incluida la carpeta `.github`; si no la ves, activa "mostrar archivos ocultos"). Pulsa **Commit changes**.
3. Ve a la pestaña **Actions**: verás "Build uChain" en marcha (~8-10 min).
4. Cuando salga en verde, entra en la ejecución y abajo, en **Artifacts**, descarga `uChain-Windows` (o `uChain-macOS`).

### Opción B — Compilar en tu PC (Windows)

Necesitas: **Visual Studio 2022 Community** (con "Desarrollo para el escritorio con C++"), **CMake** y **Git**.

```bat
cd ruta\a\uChain
cmake -B build -A x64
cmake --build build --config Release --target uChain_All
```

El plugin queda en `build\uChain_artefacts\Release\VST3\uChain.vst3`.

---

## Instalar en FL Studio

**Windows**
1. Copia la carpeta **`uChain.vst3`** entera en `C:\Program Files\Common Files\VST3\`
2. FL Studio → **Options → Manage plugins → Find installed plugins** (o *Find more plugins*).
3. Busca **uChain** en la lista y marca la estrella para tenerlo a mano.
4. Ponlo en el **insert del mixer** de tu pista de voz.

**Mac**
1. Copia `uChain.vst3` en `~/Library/Audio/Plug-Ins/VST3/` (y `uChain.component` en `~/Library/Audio/Plug-Ins/Components/` si quieres AU).
2. Como no está firmado por Apple, ejecuta una vez en Terminal:
   `xattr -cr ~/Library/Audio/Plug-Ins/VST3/uChain.vst3`
3. Re-escanea en FL Studio como arriba.

FL Studio compensa la latencia del plugin automáticamente (~2 ms).

---

## Cómo sacarle el máximo a un micro malo

1. **Graba bien**: picos entre -12 y -6 dBFS, a 10-15 cm del micro, con anti-pop (aunque sea un calcetín sobre un aro), y con mantas/ropa detrás de ti para matar la reverb de la habitación. Ningún plugin arregla una sala que suena a baño.
2. **Orden en el mixer**: afinador (Auto-Tune / Pitcher / Graillon) → **uChain** → nada más.
3. Empieza por un **preset** de tu estilo (o *Bad Mic Rescue* si el micro es muy malo).
4. Sube **MIC RESCUE** hasta que la voz deje de sonar a "caja" o a teléfono.
5. Si se oye ruido entre frases, sube **GATE**. Si corta finales de palabra, bájalo.
6. **PUNCH** hasta que la voz se mantenga delante del beat; **AIR** hasta que brille sin pinchar (si pincha, sube **DE-ESS**).
7. Ad-libs: duplica la pista con el preset *Ad-libs* (más WIDTH, DELAY y REVERB).

---

## Para los curiosos

- `Source/DSP/` — todo el procesado en C++ sin dependencias (`DspBlocks.h`, `SpaceFx.h`, `VocalChain.h`). Los estilos se definen en `makeVoicing()`.
- `tests/test_dsp.cpp` — banco de pruebas offline con una "voz de micro malo" sintética (ruido, rumble, caja, dureza, eses). `cmake -B build -DUCHAIN_BUILD_TESTS=ON` y ejecuta `uchain_dsp_tests`.
- Hecho con [JUCE](https://juce.com) 8 (licencia dual AGPLv3 / comercial: para uso personal no tienes que hacer nada; si lo vendes o distribuyes cerrado, revisa su licencia).
