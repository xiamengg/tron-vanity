@echo off
chcp 936 >nul
cd /d "%~dp0"
node verify_all.mjs "%~dp0"
pause
