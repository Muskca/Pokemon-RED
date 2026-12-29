# Pokémon RED — motor nativo (desarrollo 0.6)

Este directorio contiene el fork reproducible de Azahar 2127.1.1, base exacta `5f885223e336d9059835cc37255a3999f7dcb042`.
El parche se aplica al **código del emulador**, no al ejecutable ni a ventanas de otro proceso.
Incluye las modificaciones PokeLink ya existentes de perfil/red y los cambios nuevos de RED. No incluye ROMs, partidas, música oficial ni la colección de gráficos de Showdown.

## Arquitectura y estado

* Los dos `GRenderWindow` reales forman parte del árbol Qt de la ventana principal antes de crear sus objetivos de renderizado. Se usa el backend de Azahar, sin captura, copia de framebuffer, SetParent de Windows ni procesos auxiliares.
* La lectura de equipo utiliza la memoria virtual del proceso emulado identificado por Title ID. Se ejecuta en el hilo del emulador después de RunLoop, como máximo cada 250 ms. Se validan los punteros de los seis objetos, el orden del equipo, el checksum PK6/PK7 y los datos de estadísticas. No se escribe a memoria o a partidas.
* El mapa se toma del identificador de zona en ese mismo proceso. La transición se confirma con dos lecturas. Se obtiene la tabla de zona/área de la RomFS y los encuentros de la ROM cargada, incluidos los datos randomizados. No hay selector manual, ni archivos de encuentros prefabricados.
* Gen VI: X/Y 1.0 y 1.5 y Rubí Omega/Zafiro Alfa 1.0 y 1.4: direcciones publicadas, aún sin prueba de juego real en RED.
* Gen VII: Sol/Luna y Ultrasol/Ultraluna 1.0: direcciones publicadas; las actualizaciones 1.2 y variantes que cambien las estructuras de memoria aún requieren validación. Si no se valida el equipo o la zona, se muestra espera, no una ubicación falsa.
* Los encuentros normales, métodos de Gen VI y las tablas día/noche/SOS de Gen VII se leen nativamente. Los encuentros especiales definidos fuera de esas tablas (p.ej. algunas interacciones fijas/CRO) quedan pendientes. El panel no decide qué método de encuentro está activo.
* Los modelos se cargan desde carpeta local de archivos GIF/PNG autorizados; los modelos fuera de pantalla se pausan. No se incluye paquete de modelos de terceros.
* Los títulos Pokémon usan el almacenamiento normal de Azahar, para no redirigir automáticamente guardados de instalaciones 0.5. Los demás títulos conservan el comportamiento previo de PokeLink.
* El diseño mantiene la relación horizontal 69/31 y el área táctil abajo a la derecha. La ficha se abre por hover de un segundo. Los controles y contextos de Azahar siguen siendo nativos.

## Compilación

El archivo `motor-red-2127.1.1.patch` contiene las diferencias completas contra el commit oficial; el origen base se obtiene con sus submódulos. Desde Windows con Git, Visual Studio 2022 Build Tools (Desktop development with C++), CMake y Ninja:

```powershell
git clone --recurse-submodules https://github.com/azahar-emu/azahar.git motor-src
git -C motor-src checkout 5f885223e336d9059835cc37255a3999f7dcb042
git -C motor-src submodule update --init --recursive
git -C motor-src apply --check "$PWD/motor-red-2127.1.1.patch"
git -C motor-src apply "$PWD/motor-red-2127.1.1.patch"
cmake -S motor-src -B build-red -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_FFMPEG=OFF -DENABLE_QT_UPDATE_CHECKER=OFF -DENABLE_LTO=OFF -DENABLE_TESTS=OFF -DCITRA_WARNINGS_AS_ERRORS=OFF
cmake --build build-red --target citra_meta --parallel 3
cmake --build build-red --target bundle --parallel 3
```

La compilación de Windows debe ejecutarse con un entorno de compilación x64 de MSVC inicializado. El archivo build-windows.yml contiene una receta de GitHub Actions preparada, no ejecutada ni publicada. El artefacto portable no reemplaza ni modifica automáticamente 0.5.

## Pruebas realizadas

* Compilación y enlace C++ del fork completo en Linux x64.
* Prueba con dos instancias reales de GRenderWindow de Azahar y sus objetivos de software dentro de un único QWidget, tamaño 962x862 / 432x320 a resolución de test; liberación y separación normal. Ejecutada en Qt offscreen, no en Windows.
* Fixtures sintéticos de memoria y RomFS: orden del equipo por punteros, cambio de zona, rechazo de puntero corrupto, selectores de GARC XY, mapeo Gen VII zona → mundo → área, tablas día/noche y rechazo de LZ11 malformado.
* El parche se comprobó con `git apply --check` sobre la fuente de referencia.

**Pendiente:** prueba de juego real en Windows, GPU OpenGL/Vulkan con ambos objetivos, telemetría por versiones, rendimiento observado durante juego, modelos locales y validación de guardados. No se considera una versión final hasta pasar esas pruebas.

## Licencia y referencias de implementación

Azahar — GPL-2.0-or-later / GPL-3.0 compatible. Licencia de distribución del fork: GPL-3.0-or-later. Los módulos nuevos son GPL-3.0-or-later. Se conserva la licencia del motor.
- https://github.com/azahar-emu/azahar/tree/5f885223e336d9059835cc37255a3999f7dcb042
- Datos de estructuras en memoria procedentes de souldew (GPL-3.0), `shared/live/gen67.mjs`, `shared/data/addresses.json`, `shared/live/ctrzones.mjs`. Commit consultado: `5e303bb6112160ce050846f3a979fe43658f9c9e`. https://github.com/souldewapp/souldew
- Formatos de encuentros: UPR-ZX (GPL-3.0), `Gen6RomHandler.java`, `Gen7RomHandler.java`, `Mini.java` (basado en pk3DS de Kaphotics). https://github.com/Ajarmar/universal-pokemon-randomizer-zx
- Textos españoles de especies, movimientos, habilidades, objetos y localizaciones: PKHeX (Kaphotics y contribuidores, GPL-3.0) https://github.com/kwsch/PKHeX.
- Los códigos, nombres y estadísticas se leen de material local del jugador; nombres de referencia en las tablas GPL indicadas. No se concede licencia sobre las marcas o los gráficos de terceros.
