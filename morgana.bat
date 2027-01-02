@echo off
rem Native C++20 launcher for Morgana Engine (Windows). Zero-JVM: no Java required.
rem With no arguments, launches morgana_server_app on games/blank (--ws-port 7002).
setlocal EnableExtensions

set "REPO_ROOT=%~dp0"
if "%REPO_ROOT:~-1%"=="\" set "REPO_ROOT=%REPO_ROOT:~0,-1%"
cd /d "%REPO_ROOT%"

set "SRV="
for %%P in (
    "%REPO_ROOT%\build\cpp\engine-server\morgana_server_app.exe"
    "%REPO_ROOT%\build\cpp\engine-server\Release\morgana_server_app.exe"
    "%REPO_ROOT%\build\cpp\engine-server\RelWithDebInfo\morgana_server_app.exe"
) do (
    if exist "%%~P" if not defined SRV set "SRV=%%~P"
)

if not defined SRV (
    echo Native morgana_server_app.exe not found. Configure and build with: 1>&2
    echo   cmake -B build/cpp -S . -G Ninja 1>&2
    echo   cmake --build build/cpp --parallel 1>&2
    exit /b 1
)

if "%~1"=="" (
    echo Starting Morgana dedicated server on games/blank (--ws-port 7002^). Run client-cpp\build\morgana_client.exe --connect 127.0.0.1:7002 to play, or .\new-game.bat to create a new game.
    "%SRV%" --game games/blank --ws-port 7002
) else (
    "%SRV%" %*
)
exit /b %ERRORLEVEL%
