@echo off
cd /d "%~dp0"
title Rock Band 4 online: host
call "%~dp0need-node.cmd" || exit /b 1
node client\host.mjs --steam %*
if not defined RB4_ONLINE_HIDDEN pause
