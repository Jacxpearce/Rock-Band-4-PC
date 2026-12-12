@echo off
rem Starts build_all.ps1 (the build, its progress shown in this window). Double-click this file, or run build_all.ps1
rem from PowerShell. -ExecutionPolicy Bypass: for this run only, so Windows does not refuse the unsigned script.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build_all.ps1"
exit /b %errorlevel%
