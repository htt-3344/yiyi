@echo off
rem 请在 “x64 Native Tools Command Prompt for VS” 里运行本脚本（该环境下 cl 已在 PATH 中）
rem 也可以在普通的 cmd 里先执行 vcvars64.bat
chcp 65001 >nul
where cl >nul 2>nul
if errorlevel 1 (
    echo [x] 找不到 cl.exe，请从 Visual Studio 的 "x64 Native Tools 命令提示符" 启动后再运行本脚本
    pause
    exit /b 1
)
cl /nologo /W4 /utf-8 /Fe:sokoban.exe sokoban.c
if errorlevel 1 (
    echo [x] 编译失败
    pause
    exit /b 1
)
echo [ok] 已生成 sokoban.exe
