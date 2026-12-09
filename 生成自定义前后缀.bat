@echo off
chcp 936 >nul
setlocal
cd /d "%~dp0"
echo 提示：前缀/后缀支持 ? 作为通配符；前缀可留空，后缀不能为空。
set /p PREF=请输入地址前缀（可留空）: 
set /p SUFF=请输入地址后缀（如 abcde）: 
if "%SUFF%"=="" ( echo 后缀不能为空 & pause & exit /b )
tron-vanity.exe --mode match --prefix "%PREF%" --suffix "%SUFF%"
pause
