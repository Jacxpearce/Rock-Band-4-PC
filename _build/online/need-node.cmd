@echo off
rem Hosting runs on Node.js, which is not part of this package. Joining a friend does not need it.
node -e "process.exit(Number(process.versions.node.split('.')[0]) >= 24 ? 0 : 1)" >nul 2>nul && exit /b 0
echo Hosting needs Node.js 24 or newer. Its download page opens now: install it, then try again.
start "" https://nodejs.org/en/download
if not defined RB4_ONLINE_HIDDEN pause
exit /b 1
