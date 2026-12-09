# GTAVXR 1.0.5 PSVR2.7 — DriveV compatibility

This update adds optional **DriveV 7.5 Legacy** handling to GTA V Legacy Story Mode on PSVR2 Sense and Quest 3 Touch. The fork supplies the compatibility code. Enable DriveV separately for each Suite profile where you want its vehicle physics.

## Upgrade your existing launcher

1. Close GTA and GTAVXR Suite. Extract **GTAVXR-1.0.5-PSVR2.7.zip**. Download [Switch-GTAVXR.ps1](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.7/Switch-GTAVXR.ps1) and replace the copy beside **Switch-GTAVXR.bat**, then run the batch file.
2. If prompted, select **GTAVXR.exe** from the **Target** field in your usual GTAVXR shortcut's properties. The standard path is `%LOCALAPPDATA%\Programs\GTAVXR\GTAVXR.exe`. Choose **1. Use PSVR2 port**. The switcher accepts official 1.0.5, public PSVR2.1 through PSVR2.6 and the tested DriveV preview.
3. Open the same shortcut and profile. If **DriveV 7.5** is already enabled from the preview, you can start driving.

If you previously selected the GTA folder's `GTAVXR_SourceBaseline.exe`, the updated switcher skips that saved path and looks for a verified launcher. If you still use the original PSVR2.7 script, delete `launcher-path.local.txt` beside the script and select the shortcut target on the next run.

## Add DriveV to a profile

1. Download **DriveV-7.5-GTAVXR.zip** from this release. Keep it zipped. In the updated launcher, choose **Mods → Add mod** and select that ZIP. It fetches PermissionToLand’s original 7.5 archive and verifies its SHA-256.
2. In **Play → your profile → Mods**, enable **DriveV** and start the game.
3. For offline use, or if the download fails, select the author’s original **6b9a30-DriveV 7.5.zip** directly in **Mods → Add mod**. The launcher reads its Legacy installer and creates the same card. [Original DriveV download by PermissionToLand](https://www.gta5-mods.com/vehicles/drive-v-realistic-driving-car-handling)

To restore the profile’s previous handling, clear its **DriveV** card and relaunch. To return to upstream, clear the card first, close GTA and Suite, run the switcher and choose **2. Restore upstream 1.0.5**.

## What changes on the road

- Suite merges DriveV’s four handling tables, including three DLC overrides. Acceleration, braking, traction, suspension and bike lean follow the author’s values. On the Bati, for example, drive force changes from 0.30 to 0.514, brake force from 1.4 to 0.8, and maximum bank angle from 38° to 40°.
- The import covers handling only. Other DriveV options, including the Enhanced installer, are outside this integration.
- **Bike Stabiliser** still smooths the lateral and vertical movement of the seated VR view and carries the hands with it. Leave it enabled if you prefer that comfort effect. DriveV changes how the vehicle itself moves.
- DriveV works with the fork’s virtual steering and with existing GTA input mappings. Physical wheel and pedal hardware was unavailable for testing. The fork adds no wheel driver or force-feedback settings.

PSVR2.7 also includes the previous release’s controls, rider fit, per-eye sharpening and optional MVGA lighting. [PSVR2.6 changes and MVGA setup](https://github.com/satyaloka93/GTAVXR/releases/tag/v1.0.5-psvr2.6)
