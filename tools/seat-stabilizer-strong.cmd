@if not exist "%LOCALAPPDATA%\GTAVXR-PSVR2" mkdir "%LOCALAPPDATA%\GTAVXR-PSVR2"
@(echo 0.6 0.06 0.08)> "%LOCALAPPDATA%\GTAVXR-PSVR2\gtavxr_seat_stabilizer.txt"
@echo Seat stabiliser STRONG (0.6 Hz, 6 cm sideways, 8 cm vertical). Bikes only. Takes effect within a few seconds.
@timeout /t 3 >nul
