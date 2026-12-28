@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto missing
for /f "usebackq tokens=*" %%A in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%A"
if not defined VS goto missing
call "%VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 goto failed
cd /d "%~dp0"
where cmake >nul 2>&1 || goto missing
where ninja >nul 2>&1 || goto missing
if not exist motor\GIT-COMMIT (
  if not exist motor mkdir motor
  tar -xf PokeLink.tar.xz -C motor || goto failed
)
if not exist motor\src\common\pokelink.h goto failed
cmake -S motor -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DENABLE_FFMPEG=OFF -DENABLE_QT_UPDATE_CHECKER=OFF -DCITRA_WARNINGS_AS_ERRORS=OFF -DENABLE_LTO=OFF -DENABLE_ROOM_STANDALONE=OFF || goto failed
cmake --build build --target citra_meta --parallel 3 || goto failed
cmake --build build --target bundle --parallel 3 || goto failed
if not exist build\bundle\azahar.exe goto failed
echo Compilacion terminada. Ejecuta build\bundle\azahar.exe
explorer "%CD%\build\bundle"
pause
exit /b 0
:missing
echo Instala Visual Studio 2022 Build Tools con Desarrollo para escritorio con C++, SDK de Windows y herramientas CMake y Ninja.
pause
exit /b 2
:failed
echo Fallo la compilacion. Revisa el primer error que figura arriba.
pause
exit /b 1
