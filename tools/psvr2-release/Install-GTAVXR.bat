@echo off
setlocal
call "%~dp0Switch-GTAVXR.bat" -Mode Install %*
set "rc=%errorlevel%"
pause
exit /b %rc%
