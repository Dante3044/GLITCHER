# GLITCHER (ASTRAX)

Efecto de glitch estructural. **Solo Windows x64, VST3.** C++17 / JUCE 8.0.13.

## Compilar en GitHub
1. Crea un repositorio nuevo y sube el contenido de esta carpeta.
2. Comprueba que exista `.github/workflows/build-windows.yml`. Si no se subió, créalo en GitHub y pega su contenido.
3. En **Actions**, descarga `GLITCHER-Windows-x64`.
4. Copia `GLITCHER.vst3` a `C:\Program Files\Common Files\VST3\` y reescanea en FL Studio.

## Controles
| Perilla | Qué hace |
|---|---|
| GLITCH | Intensidad (curva `x^0.65`). En 0 % la señal pasa intacta |
| RANDOM | Frecuencia y variedad de las anomalías |

Shift + arrastre = ajuste fino. Doble clic = valor inicial.

Las anomalías siguen el tempo y la rejilla del proyecto. Con el transporte parado usan el último tempo
conocido (120 si el host no lo da). Son aleatorias: para conservar una toma, grábala.

## Anomalías
Stutter rolls con escalones de tono y ratchet, reversa, salto a audio anterior, cortes de paquetes,
sample & hold asimétrico y colapso de peine, sobre un retardo estéreo cuyos tiempos saltan.

## Estructura
    Source/Dsp/GlitchEngine.*   motor de audio
    Source/PluginProcessor.*    parámetros, transporte, FIFO hacia la interfaz
    Source/PluginEditor.*       chasis, onda, glitch del sticker, perillas
    Assets/                     PNG incrustados (generados con tools/make_assets.py)
    Tests/                      transparencia, GLITCH, RANDOM, techo, memoria, estado

JUCE tiene licencia propia (AGPLv3 o comercial).
