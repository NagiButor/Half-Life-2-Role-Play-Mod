@echo off
setlocal
title Relocation City 27 - Deferred / GTX 960M
rem Force Deferred at DLL startup even when the archived renderer is Forward.
rem The profile is executed after Source loads the user's ordinary config.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0setup_and_launch.ps1" -ExtraArgs "+r_deferred 1 +r_forwardplus 0 +exec meridian_960m.cfg" %*
if errorlevel 1 (
    echo.
    pause
    exit /b 1
)
