@echo off
chcp 936 >nul
cd /d "%~dp0"
if not exist "tron-vanity.ini" ( echo 未找到 tron-vanity.ini，请先编辑配置文件或使用一键脚本。 & pause & exit /b )
tron-vanity.exe
pause
