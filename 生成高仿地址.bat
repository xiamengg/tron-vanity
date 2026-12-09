@echo off
cd /d "%~dp0"
if not exist address.txt ( echo 请先在 address.txt 中填入要仿的地址，一行一个 & pause & exit /b )
tron-vanity.exe --mode match --file address.txt --qian 3 --hou 4
pause
