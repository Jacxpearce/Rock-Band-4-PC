@echo off
title Rock Band 4 online: join
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0client\join.ps1"
if errorlevel 1 if not defined RB4_ONLINE_HIDDEN pause
