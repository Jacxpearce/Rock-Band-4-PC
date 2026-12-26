@echo off
cd /d "%~dp0"
title Rock Band 4 online: test on this PC
call "%~dp0need-node.cmd" || exit /b 1
node client\host.mjs %*
pause
