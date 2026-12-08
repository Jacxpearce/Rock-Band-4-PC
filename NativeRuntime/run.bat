@echo off
rem Runs the game's code with the native runtime, from the developer copy of the game's modules.
cd /d "%~dp0"
rem set RB4NATIVE_TRACE_MUTEX=1
build\RB4Native.exe "%~dp0..\_build\_dev_game_code_do_not_ship" "%~dp0..\RB4Recomp\assets"
echo exit code %errorlevel%>> build\RB4Native.log
