# LioPrismal
Sintetizador + sampler VST3 para Windows 10 (64 bits), pensado para FL Studio 21.

## Compilar en GitHub
1. En github.com: New repository > nombre `LioPrismal` > Create.
2. "uploading an existing file": arrastra el CONTENIDO de la carpeta descomprimida (incluida `.github`) y pulsa Commit changes.
3. Pestaña Actions > "Compilar LioPrismal". Espera a que salga en verde.
4. Abre esa ejecución y descarga `LioPrismal-VST3-Windows` (Artifacts).

## Instalar en FL Studio 21
1. Copia la carpeta `LioPrismal.vst3` en `C:\Program Files\Common Files\VST3`.
2. Options > Manage plugins > Find installed plugins.
3. Añádelo desde el Channel rack como instrumento.

## Biblioteca de sonidos
Pulsa **Biblioteca**, luego **Carpeta...** y elige una carpeta con tus WAV, AIFF, FLAC o MP3. Haz clic en un archivo para cargarlo en el sampler. La carpeta se recuerda con el proyecto.

JUCE tiene su propia licencia (AGPLv3 o comercial): revísala antes de distribuir o vender.
