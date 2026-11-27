@echo off
REM ============================================================
REM  vscode_build.bat  -  Called by VS Code tasks to build one .c
REM
REM  Usage:  vscode_build.bat <path-to-source.c>
REM
REM  NOTE: keep ASCII-only. cmd reads .bat in OEM codepage 936.
REM ============================================================

chcp 65001 >nul
setlocal

set "SRC=%~1"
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

REM ---- build into the source's own folder ----
pushd "%~dp1"

echo [BUILD] %~nx1
cl /nologo /W3 /utf-8 "%~nx1"
set "RC=%ERRORLEVEL%"

popd

if not "%RC%"=="0" (
    echo.
    echo [ERROR] build failed with code %RC%
    exit /b %RC%
)

echo [OK] build succeeded
exit /b 0
