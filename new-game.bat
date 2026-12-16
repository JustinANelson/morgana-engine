@echo off
setlocal EnableExtensions
set "REPO_ROOT=%~dp0"
if "%REPO_ROOT:~-1%"=="\" set "REPO_ROOT=%REPO_ROOT:~0,-1%"
where node >nul 2>&1
if errorlevel 1 (
    echo Node.js 18+ is required to run the Morgana Game Generator. Install it from https://nodejs.org/ 1>&2
    exit /b 1
)
node "%REPO_ROOT%\tools\game-dev\cli.mjs" create %*
exit /b %ERRORLEVEL%
