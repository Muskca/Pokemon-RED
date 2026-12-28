@echo off
cd /d "%~dp0"
RedPlay.exe
if errorlevel 1 pause
