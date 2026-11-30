@if not exist "%LOCALAPPDATA%\GTAVXR-PSVR2" mkdir "%LOCALAPPDATA%\GTAVXR-PSVR2"
@(echo 0)> "%LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_crouch.txt"
@echo Crouch view OFF. Takes effect within a few seconds.
@timeout /t 3 >nul
