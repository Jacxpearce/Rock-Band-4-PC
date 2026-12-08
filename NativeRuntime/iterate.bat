@echo off
rem Builds, then runs the game code with the native runtime (build\RB4Native.log).
taskkill /f /im RB4Native.exe >nul 2>&1
call "%~dp0build.bat" || exit /b 1
call "%~dp0run.bat"
