@echo off
cd /d "%~dp0"
title Rock Band 4 online: invite
call "%~dp0need-node.cmd" || exit /b 1
node client\package.mjs --steam %*
pause
