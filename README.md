# Drivocal v1

## Compilar en la nube (sin instalar nada)
1. Crea un repositorio vacío en GitHub.
2. Descomprime el ZIP y sube **todo el contenido** de la carpeta `Drivocal` a la raíz del repositorio.
   Ojo: `.github` es una carpeta oculta. Usa GitHub Desktop, o crea en la web el archivo
   `.github/workflows/build.yml` con "Add file > Create new file" y pega su contenido.
3. Pestaña **Actions** > "Build Drivocal v1" (se lanza con cada push; también con "Run workflow").
4. Al terminar en verde, descarga `Drivocal_v1-Windows` o `Drivocal_v1-macOS` desde **Artifacts**
   y descomprime (GitHub añade un ZIP exterior: hay dos niveles).

## Compilar en local
Requisitos: CMake 3.22+, Git, y Visual Studio 2022 (carga "Desarrollo para escritorio con C++")
o Xcode. La primera configuración descarga JUCE 8.0.4.

Windows:

    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release --parallel

macOS (binario universal Intel + Apple Silicon):

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel

Resultado: `build/Drivocal_artefacts/Release/VST3/Drivocal_v1.vst3` (y una app Standalone).

## Instalar en FL Studio
- Windows: copia la carpeta `Drivocal_v1.vst3` entera a `C:\Program Files\Common Files\VST3\`.
- macOS: a `/Library/Audio/Plug-Ins/VST3/`. Si macOS lo bloquea, en Terminal:
  `sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Drivocal_v1.vst3"`
- En FL: Options > Manage plugins > Find installed plugins. Marca "Drivocal v1" como favorito.
- Insértalo en un slot del canal de mezcla de la voz.

## Uso
1. Engranaje > elige 1, 2, 4 u 8 compases. Pulsa CAPTURE y dale Play: graba desde el siguiente compás.
   También puedes soltar un WAV sobre la onda (se coloca en el compás 1, al BPM actual).
2. Elige un efecto y pinta. Borrador, selección (mover, Supr para eliminar) y tijeras.
3. Ctrl/Cmd + rueda: zoom. Rueda: desplazar. Doble clic arriba: marcador de palabra.
4. PLAY previsualiza con el DAW parado (FL debe seguir procesando el plugin: desactiva Smart disable).
5. Arrastra TO DAW al Playlist. Los WAV (24 bit / 44.1 kHz) quedan en `Música/Drivocal Exports`.
   Silencia la pista original o pon el plugin en bypass para no oír la voz dos veces.

## Cómo funciona y límites
- Los efectos se renderizan fuera del hilo de audio sobre el clip capturado y `processBlock` reproduce
  ese render sincronizado con `ppqPosition`. Así Reverse y Tape son posibles y el WAV suena igual.
- Las perillas son globales (afectan a todos los bloques). Automatizar MIX, TIME, FEEDBACK, CURVE o TONE
  re-renderiza unas 20 veces por segundo como máximo; en un export rápido del DAW puede no seguirse.
  OUTPUT y Bypass sí actúan en tiempo real.
- TIME/RATE afecta a Throw y Stutter. En Demon, FEEDBACK fija la profundidad (-5 a -12 semitonos).
- Si cambias el BPM después de capturar, vuelve a capturar (no hay time-stretch).
- JUCE 8 se usa bajo AGPLv3 o licencia comercial: revísalo antes de distribuir el plugin.
