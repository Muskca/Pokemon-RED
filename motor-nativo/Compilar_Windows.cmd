@echo off
setlocal
cd /d "%~dp0"
where git >nul 2>&1 || goto missing
where cmake >nul 2>&1 || goto missing
where ninja >nul 2>&1 || goto missing
where cl >nul 2>&1
if errorlevel 1 (
  set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
  if not exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" goto missing
  for /f "usebackq tokens=*" %%A in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%A\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
)
where cl >nul 2>&1 || goto missing
if exist motor-src goto existing
git clone --no-checkout https://github.com/azahar-emu/azahar.git motor-src || goto failed
git -C motor-src checkout 5f885223e336d9059835cc37255a3999f7dcb042 || goto failed
git -C motor-src submodule update --init --recursive || goto failed
:existing
git -C motor-src apply --check "%CD%\motor-red-2127.1.1.patch" >nul 2>&1
if errorlevel 1 (
  git -C motor-src apply --reverse --check "%CD%\motor-red-2127.1.1.patch" || goto failed
) else (
  git -C motor-src apply "%CD%\motor-red-2127.1.1.patch" || goto failed
)
cl /nologo /std:c++20 /EHsc /utf-8 /O2 /I motor-src\src test_native.cpp /Fe:test_native.exe || goto failed
test_native.exe || goto failed
cmake -S motor-src -B build-red -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_FFMPEG=OFF -DENABLE_QT_UPDATE_CHECKER=OFF -DENABLE_QT_TRANSLATION=OFF -DENABLE_DISCORD_RPC=OFF -DENABLE_LTO=OFF -DENABLE_TESTS=OFF -DENABLE_WEB_SERVICE=OFF -DCITRA_WARNINGS_AS_ERRORS=OFF || goto failed
cmake --build build-red --target citra_meta --parallel 3 || goto failed
cmake --build build-red --target bundle --parallel 3 || goto failed
if not exist build-red\bundle\azahar.exe goto failed
copy /y motor-red-2127.1.1.patch build-red\bundle\ >nul
copy /y LICENSE.txt build-red\bundle\LICENSE_RED.txt >nul
copy /y README.md build-red\bundle\LEEME_RED_NATIVO.md >nul
echo Compilado: build-red\bundle\azahar.exe. No se ha modificado la instalacion 0.5.
explorer "%CD%\build-red\bundle"
pause
exit /b 0
:missing
echo Instala Git, CMake, Ninja y Visual Studio 2022 Build Tools con C++ de escritorio.
pause
exit /b 2
:failed
echo Fallo la compilacion. No se ha modificado la instalacion de RED.
pause
exit /b 1
