@echo off
rem The launcher's Online switch.
cd /d "%~dp0"
call need-node.cmd || exit /b 1
node client\online.mjs
