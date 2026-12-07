@echo off
setlocal
if exist "%~dp0th04-port.exe" (
    set "EXE=%~dp0th04-port.exe"
    set "WORKDIR=%~dp0"
) else if exist "%~dp0build\th04-port.exe" (
    set "EXE=%~dp0build\th04-port.exe"
    set "WORKDIR=%~dp0build"
) else (
    echo [th04-port] th04-port.exe not found. Please build the project or use a prebuilt release.
    pause
    exit /b 1
)
cd /d "%WORKDIR%"
if exist "%~dp0GENSO\*" (
    start "" "%EXE%" --assets "%~dp0GENSO" %*
) else (
    start "" "%EXE%" %*
)
