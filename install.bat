@echo off
setlocal EnableExtensions
chcp 65001 >nul
set "LG_CMDLINE=%CMDCMDLINE%"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\install.ps1" %*
exit /b %ERRORLEVEL%
