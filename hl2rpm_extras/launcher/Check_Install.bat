@echo off
title Relocation: City 27 - Installation Check
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup_and_launch.ps1" -CheckOnly %*
echo.
pause
