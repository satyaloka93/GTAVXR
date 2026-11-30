@echo off
setlocal
if "%~2"=="" exit /b 2
set "CL=%CL% /DGTAVXR_PSVR2_TRAINER"
call "%~dp0build_trainer.cmd" "%~dp0module" "%~dp0pugixml" "%~f1" "%~f2"
exit /b %errorlevel%
