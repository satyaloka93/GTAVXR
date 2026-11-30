@if not exist "%LOCALAPPDATA%\GTAVXR-PSVR2" mkdir "%LOCALAPPDATA%\GTAVXR-PSVR2"
@(echo 2.0 0)> "%LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_near_zero_motion.txt"
@echo Near motion vectors: zero (earlier experiment), 2.0 m. Takes effect within a few seconds.
@timeout /t 3 >nul
