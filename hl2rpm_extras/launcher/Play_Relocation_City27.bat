@echo off
title Relocation: City 27 - Launcher
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup_and_launch.ps1" %*
if errorlevel 1 (
    echo.
    pause
)
