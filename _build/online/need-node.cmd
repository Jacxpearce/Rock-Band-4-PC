@echo off
rem Hosting runs on Node.js: this package's own (node\, put there by the build), else the PC's.
if exist "%~dp0node\node.exe" set "PATH=%~dp0node;%PATH%"
node -e "process.exit(Number(process.versions.node.split('.')[0]) >= 24 ? 0 : 1)" >nul 2>nul && exit /b 0
echo Hosting needs Node.js, and online\node\node.exe does not run here. Unzip the release again, or install it: its download page opens now. Then try again.
start "" https://nodejs.org/en/download
if not defined RB4_ONLINE_HIDDEN pause
exit /b 1
