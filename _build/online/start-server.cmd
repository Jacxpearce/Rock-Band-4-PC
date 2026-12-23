@echo off
cd /d "%~dp0"
title RB4PC Online
node server\main.mjs %*
pause
