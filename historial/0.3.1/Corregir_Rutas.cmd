@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "PLPATCH=%~dp0PL031"
set "PLROOT=%~dp0"
if not exist "%PLROOT%build\CMakeCache.txt" set "PLROOT=%~dp0..\"
if not exist "%PLROOT%build\CMakeCache.txt" set "PLROOT=%USERPROFILE%\Downloads\PokeLink_0.1.1_Compilar_Windows\"
if not exist "%PLROOT%build\CMakeCache.txt" goto patherror
pushd "%PLROOT%" || goto patherror
if not exist motor\src\citra_qt\citra_qt.cpp goto patherror
if not exist "%PLPATCH%\actualizar.ps1" goto patherror
set "PLROOT=%CD%"
echo Instalacion detectada: "%PLROOT%"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VS="
if not exist "%VSWHERE%" goto tools
for /f "usebackq tokens=*" %%A in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%A"
if not defined VS goto tools
call "%VS%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 goto tools
cd /d "%PLROOT%" || goto patherror
where cmake.exe >nul 2>&1 || set "PATH=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
where ninja.exe >nul 2>&1 || set "PATH=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
where cmake.exe || goto tools
where ninja.exe || goto tools
set "PLLOG=%PLROOT%\actualizacion-031.log"
powershell.exe -NoProfile -Command "& { $ErrorActionPreference='Stop'; $s=Get-Content -Raw -LiteralPath (Join-Path $env:PLPATCH 'actualizar.ps1'); & ([scriptblock]::Create($s)) }"
if errorlevel 1 goto patcherror
echo Actualizando con la compilacion anterior. Avance en actualizacion-031.log
cmake --build build --target citra_meta --parallel 3 > "%PLLOG%" 2>&1
if errorlevel 1 goto fail
cmake --build build --target bundle --parallel 3 >> "%PLLOG%" 2>&1
if errorlevel 1 goto fail
if not exist build\bundle\azahar.exe goto fail
echo PokeLink Cuenta y Drive listo. Abri azahar.exe en la carpeta que se muestra.
explorer "%PLROOT%\build\bundle"
pause
exit /b 0
:fail
echo Fallo la actualizacion. Revisa "%PLLOG%".
powershell.exe -NoProfile -Command "Get-Content -LiteralPath $env:PLLOG -Tail 20"
goto patcherror
:patherror
echo Extrae TODO el parche junto a Compilar_Windows.cmd en la carpeta original con motor y build.
goto patcherror
:tools
echo No se encontraron las herramientas C++ usadas para compilar PokeLink.
:patcherror
pause
exit /b 1
