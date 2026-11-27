@echo off
REM ============================================================
REM  play.bat  -  Build and run the tetris game
REM
REM  Just double-click this file.
REM
REM  It will:
REM     1. switch the console to UTF-8 (fixes garbled Chinese)
REM     2. find the MSVC compiler
REM     3. build tetris_play.exe if needed
REM     4. run the game
REM
REM  NOTE: keep this file ASCII-only. cmd reads .bat in the OEM
REM        codepage (936), so Chinese comments would break it.
REM ============================================================

chcp 65001 >nul
title Tetris

cd /d "%~dp0"

echo.
echo  ============================================
echo    Tetris  -  starting up
echo  ============================================
echo.

REM ---- locate the MSVC toolchain ----
set "VSDIR=C:\Program Files\Microsoft Visual Studio\18\Community"
set "MSVC=%VSDIR%\VC\Tools\MSVC\14.51.36231"
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER=10.0.26100.0"

set "CLPATH=%MSVC%\bin\Hostx64\x64\cl.exe"

if not exist "%CLPATH%" (
    echo  [ERROR] MSVC compiler not found:
    echo          %CLPATH%
    echo.
    echo  Please install Visual Studio "Desktop development with C++".
    echo.
    pause
    exit /b 1
)

set "INCLUDE=%MSVC%\include;%SDK%\Include\%SDKVER%\ucrt;%SDK%\Include\%SDKVER%\shared;%SDK%\Include\%SDKVER%\um"
set "LIB=%MSVC%\lib\x64;%SDK%\Lib\%SDKVER%\ucrt\x64;%SDK%\Lib\%SDKVER%\um\x64"
set "PATH=%MSVC%\bin\Hostx64\x64;%PATH%"

REM ---- build if missing, or if the source is newer ----
set "NEEDBUILD=0"
if not exist "tetris_play.exe" set "NEEDBUILD=1"

if "%NEEDBUILD%"=="0" (
    for %%f in ("tetris_play.c") do set "SRCTIME=%%~tf"
    for %%f in ("tetris_play.exe") do set "EXETIME=%%~tf"
    if "%SRCTIME%" GTR "%EXETIME%" set "NEEDBUILD=1"
)

if "%NEEDBUILD%"=="1" (
    echo  Building tetris_play.exe ...
    echo.
    cl /nologo /W3 /utf-8 tetris_play.c /Fe:tetris_play.exe
    if errorlevel 1 (
        echo.
        echo  [ERROR] Build failed. See the messages above.
        echo.
        pause
        exit /b 1
    )
    echo  Build OK.
    echo.
)

echo  Controls:
echo     Arrow keys or W A S D   move / rotate / drop
echo     SPACE                   hard drop
echo     P                       pause
echo     Q                       quit
echo.
echo  Starting in 2 seconds ...
REM  Use ping instead of timeout: timeout.exe is a native Windows tool
REM  and is not always on PATH when this script runs from other shells.
ping -n 3 127.0.0.1 >nul

REM ---- run the game ----
REM  Run it inside this very console so _getch() works properly.
tetris_play.exe

echo.
echo  ============================================
echo    Game exited.
echo  ============================================
echo.
pause
