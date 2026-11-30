@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Switch-GTAVXR.ps1" %*
set "rc=%errorlevel%"
if "%~1"=="" pause
exit /b %rc%
