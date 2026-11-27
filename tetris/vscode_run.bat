@echo off
REM ============================================================
REM  vscode_run.bat  -  Build one .c then run it
REM
REM  Usage:  vscode_run.bat <path-to-source.c> [integrated|external]
REM
REM     integrated  (default) run inside the VS Code terminal
REM     external              run in a separate cmd window
REM                           <- use this for keyboard games
REM
REM  NOTE: keep ASCII-only. cmd reads .bat in OEM codepage 936.
REM ============================================================

chcp 65001 >nul
setlocal

set "SRC=%~1"
set "MODE=%~2"
if "%MODE%"=="" set "MODE=integrated"

if "%SRC%"=="" (
    echo [ERROR] no source file given
    exit /b 1
)

REM ---- MSVC toolchain ----
set "VSDIR=C:\Program Files\Microsoft Visual Studio\18\Community"
set "MSVC=%VSDIR%\VC\Tools\MSVC\14.51.36231"
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER=10.0.26100.0"

if not exist "%MSVC%\bin\Hostx64\x64\cl.exe" (
    echo [ERROR] MSVC compiler not found at %MSVC%
    exit /b 1
)

set "INCLUDE=%MSVC%\include;%SDK%\Include\%SDKVER%\ucrt;%SDK%\Include\%SDKVER%\shared;%SDK%\Include\%SDKVER%\um"
set "LIB=%MSVC%\lib\x64;%SDK%\Lib\%SDKVER%\ucrt\x64;%SDK%\Lib\%SDKVER%\um\x64"
set "PATH=%MSVC%\bin\Hostx64\x64;%PATH%"

pushd "%~dp1"

echo [BUILD] %~nx1
cl /nologo /W3 /utf-8 "%~nx1"
if errorlevel 1 (
    echo.
    echo [ERROR] build failed
    popd
    exit /b 1
)
popd

set "EXE=%~dp1%~n1.exe"

if /i "%MODE%"=="external" (
    echo [RUN] external window: %EXE%
    REM  start "" opens a separate console window.
    REM  cmd /k keeps it open after the program exits.
    start "Tetris" cmd /c "chcp 65001 >nul & title Tetris & "%EXE%" & echo. & echo [program exited] & pause"
    exit /b 0
)

echo [RUN] integrated terminal: %EXE%
echo.
"%EXE%"
echo.
echo [program exited]
exit /b 0
