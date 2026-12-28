@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || goto badpath
set "ROOT=%CD%"
echo Carpeta de trabajo: "%ROOT%"
for %%F in (CMakeLists.txt GIT-COMMIT src\common\pokelink.h src\common\pokelink_speed.h src\citra_qt\pokelink_qt.h src\citra_qt\citra_qt.cpp externals\sdl2\SDL\CMakeLists.txt externals\boost\boost\version.hpp) do (
  if not exist "%ROOT%\motor\%%F" (
    echo Falta motor\%%F
    echo Extrae TODO el ZIP en C:\PL2 y abri el CMD desde esa carpeta.
    echo Si lo abriste dentro del ZIP, cerra esta ventana y usa Extraer todo.
    pause
    exit /b 1
  )
)
set "VS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto missing
for /f "usebackq tokens=*" %%A in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%A"
if not defined VS goto missing
call "%VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 goto failed
cd /d "%ROOT%" || goto badpath
if not defined WindowsSdkDir goto missing
where cl.exe || goto missing
where cmake.exe >nul 2>&1 || set "PATH=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
where ninja.exe >nul 2>&1 || set "PATH=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
where cmake >nul 2>&1 || goto missing
where ninja >nul 2>&1 || goto missing
cmake --version || goto missing
ninja --version || goto missing
echo Configurando el motor. La primera vez CMake descarga Qt por internet.
set "LOG=%ROOT%\compilacion.log"
echo Configuracion de PokeLink > "%LOG%" || goto badpath
cmake -S "%ROOT%\motor" -B "%ROOT%\build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DENABLE_FFMPEG=OFF -DENABLE_QT_UPDATE_CHECKER=OFF -DCITRA_WARNINGS_AS_ERRORS=OFF -DENABLE_LTO=OFF -DENABLE_ROOM_STANDALONE=OFF >> "%LOG%" 2>&1 || goto failed
echo Compilando. Para ver el avance abri compilacion.log. Puede tardar varios minutos.
cmake --build "%ROOT%\build" --target citra_meta --parallel 3 >> "%LOG%" 2>&1 || goto failed
echo Preparando el ejecutable y sus bibliotecas.
cmake --build "%ROOT%\build" --target bundle --parallel 3 >> "%LOG%" 2>&1 || goto failed
if not exist build\bundle\azahar.exe goto failed
echo Compilacion terminada. Ejecuta build\bundle\azahar.exe
explorer "%CD%\build\bundle"
pause
exit /b 0
:badpath
echo No se pudo usar la carpeta. Extrae todo a una carpeta local con permiso de escritura.
pause
exit /b 3
:missing
echo Instala Visual Studio 2022 Build Tools con Desarrollo para escritorio con C++, SDK de Windows y herramientas CMake y Ninja.
pause
exit /b 2
:failed
echo No se pudo completar la compilacion.
if defined LOG echo Revisa "%LOG%"
if defined LOG powershell.exe -NoProfile -Command "Get-Content -LiteralPath $env:LOG -Tail 25"
pause
exit /b 1
