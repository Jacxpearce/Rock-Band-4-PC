@echo off
cd /d "%~dp0"
title RB4PC Online
call need-node.cmd || exit /b 1
node server\main.mjs %*
pause
