@if not exist "%LOCALAPPDATA%\GTAVXR-PSVR2" mkdir "%LOCALAPPDATA%\GTAVXR-PSVR2"
@(echo 0)> "%LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_near_zero_motion.txt"
@echo Windshield motion fix OFF (original behaviour). Takes effect within a few seconds.
@timeout /t 3 >nul
