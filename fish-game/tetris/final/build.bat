@echo off
REM ============================================================
REM  build.bat  -  Compile C files with MSVC
REM
REM  Usage:
REM     build.bat              compile every .c in this folder
REM     build.bat file.c       compile the given file
REM
REM  Note: include/lib paths are set directly, no vcvars needed.
REM
REM  NOTE: keep this file ASCII-only. Writing Chinese here breaks
REM        cmd, because cmd reads .bat in the OEM codepage (936)
REM        while the file would be saved as UTF-8.
REM ============================================================

REM Switch console to UTF-8 so any non-ASCII compiler output shows correctly.
chcp 65001 >nul

set "VSDIR=C:\Program Files\Microsoft Visual Studio\18\Community"
set "MSVC=%VSDIR%\VC\Tools\MSVC\14.51.36231"
set "SDK=C:\Program Files (x86)\Windows Kits\10"
set "SDKVER=10.0.26100.0"

set "INCLUDE=%MSVC%\include;%SDK%\Include\%SDKVER%\ucrt;%SDK%\Include\%SDKVER%\shared;%SDK%\Include\%SDKVER%\um"
set "LIB=%MSVC%\lib\x64;%SDK%\Lib\%SDKVER%\ucrt\x64;%SDK%\Lib\%SDKVER%\um\x64"
set "PATH=%MSVC%\bin\Hostx64\x64;%PATH%"

if "%~1"=="" (
    for %%f in (*.c) do (
        echo [BUILD] %%f
        cl /nologo /W3 /utf-8 %%f
    )
) else (
    cl /nologo /W3 /utf-8 %*
)
