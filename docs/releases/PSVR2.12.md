# GTAVXR 1.0.5 PSVR2.12

For GTA V Legacy Story Mode on Windows x64, with PSVR2 Sense or Quest Touch through OpenXR.

## What changed since PSVR2.11

- **Stereo thunder** follows the bass in GTA’s left and right audio channels on foot and while driving. Quiet rolls fade, louder cracks build and the hands can feel different levels. GTA mixes multiple sounds together, so other bass can contribute. During thunderstorms the port suppresses generic gamepad rumble to avoid repeating pulses.
- **Optional rain taps** use a connected PSVR2 Sense bridge on foot and on exposed, gripped handlebars. They respond to rain intensity and shelter. The strength slider now gives more range above 100%.
- **Vehicle feedback** pauses road vibration in the air and adds an impact and softer rebound on landing. Engine, road and landing signals use gripped hands. Losing the bridge returns driving feedback to OpenXR at the same requested strength. A playing radio switches to RPM feedback to keep music out of the motors.
- **One Haptics page** under **VR Settings → Haptics** holds strength, Vehicle Rumble, Weather Haptics and PSVR2 Rain Taps. Turn off Rain Taps to keep thunder alone. Turning off Weather Haptics disables both effects and uses RPM during storms.
- **VisualV 1.0.630 (Extended VR)** expands support from 31 to 55 files, with cloud textures, skydome, lens flares, water, fire, lightning and additional timecycles. The importer fixes the fire settings header for Legacy. Trainer now handles a missing camera view when changing cloud types or using Reset.
- **Installer updates** let you upgrade from PSVR2.11 and replace an existing VisualV Original textures card with Extended VR. Existing PSVR2.11 Sense Bridge users can keep the same executable.

## Install or update

Close GTA and GTAVXR Suite first. If your last session was interrupted, reopen the current Suite, let it recover and close it. **Choose one installer.** All three install the same launcher. Keep your existing profile and shortcut.

| Download | When to use it |
| --- | --- |
| [Windows setup](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.12/GTAVXR-PSVR2.12-Setup.exe) | Recommended for most players. Double-click and choose **1** to install or upgrade, **2** for upstream, **3** to check the active build, or **4** to choose a different launcher explicitly. |
| [Full ZIP](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.12/GTAVXR-1.0.5-PSVR2.12.zip) | Includes the same setup EXE, BAT files, VisualV and MVGA installers, DriveV import, Sense helper and optional Cheeky DLL. Extract all into a folder you can keep. Run the setup EXE or **Install-GTAVXR.bat**. |
| [Portable PowerShell switcher](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.12/Switch-GTAVXR.ps1) | For script users. Replace the old script beside **Switch-GTAVXR.bat** and run that BAT, or use the commands below. Both standalone downloads carry their own patch and manifest. |

1. **Existing installation** — choose the **GTAVXR.exe** you normally launch. For multiple installations use setup option **4** and check the shortcut’s **Properties → Target**. Avoid GTA5.exe and GTAVXR_SourceBaseline.exe in the game folder. Direct upgrades cover official 1.0.5 and public PSVR2.1 through PSVR2.11.
2. **First installation** — if no launcher is found, select **2** at the separate location prompt to install under `%LOCALAPPDATA%\Programs\GTAVXR`. Setup can download and verify the official 1.0.5 launcher. Complete Suite setup for GTA V Legacy.
3. Look for **Verified launcher build: 1.0.5-psvr2.12**. Open the printed launcher path. Select your profile and **Play**. The trainer, OpenXR integration and companion load automatically. The optional Sense app starts separately. The full release ZIP belongs outside Suite’s Mods list.

## Optional VisualV 1.0.630

Install PSVR2.12 and finish Suite setup first. **Updating the launcher alone keeps the existing graphics card.** To get Extended VR, choose one of the following methods. The public release includes the importer and installer. Supply your own VisualV files.

1. **Import in Suite.** Open **Mods → Add mod**. Choose the intact **VisualV-1.0.630-GTAVXR-Extended.zip** or extract the author’s outer download and select the main **installation via modPackage → VisualV.oiv**. Enable **VisualV 1.0.630 (Extended VR)**. Turn off MVGA, VisualV (VR native) and any other VisualV import in that profile. DriveV can remain enabled.
2. **Guided setup.** Close GTA and Suite. Run [GTAVXR-VisualV-Setup.exe](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.12/GTAVXR-VisualV-Setup.exe) from the full ZIP’s **optional/VisualV** folder. Check your profile. Use **Browse** to select the Extended ZIP or the main OIV, then **Install and enable**. Confirm replacement when upgrading. Leaving the file field blank with a card installed reuses that card. Setup deselects native MVGA and the older hybrid in the selected profile.

**Verify the card name in Mods.** Original textures is the previous 31-file pack. Extended VR replaces it under the same library ID, so all profiles using this card will see the new files. The older VR native hybrid is a separate card. Enable only one graphics pack in each profile.

**Rollback.** To use Original textures again, import your previous 31-file Original textures ZIP while still on PSVR2.12. Disable Extended VR before switching to an older launcher or upstream. The guided tool’s **Disable VisualV** option keeps the files in your library.

## Other optional components

- **MVGA 2.65** — run [GTAVXR-MVGA-Setup.exe](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.12/GTAVXR-MVGA-Setup.exe) after closing GTA and Suite. Reuse the existing card or select **Make Visuals Great Again - v2.65.zip**. Choose your profile and **Install and enable**. This deselects native VisualV there. The lighting adjustment affects all MVGA profiles. **Restore lighting** undoes it. The graphics installers support libraries and games on separate drives.
- **DriveV 7.5** — import **optional/DriveV-7.5-GTAVXR.zip** through **Mods → Add mod** and enable DriveV. The small import downloads the verified archive. For offline use select the original **6b9a30-DriveV 7.5.zip**. Existing users can keep their selection.
- **Sense haptics** — with SteamVR, PSVR2 Toolkit and Sense controllers connected, run **optional/GTAVXR-Sense-Bridge.exe**. Close it to resume standard OpenXR feedback. Quest uses OpenXR. Cheeky is optional.

## Restore upstream or troubleshoot

Disable fork-only graphics in your profile first. Close GTA and Suite, then use **2** in the same setup EXE or **Switch-GTAVXR.bat**. Keep **GTAVXR.upstream-1.0.5.exe.bak** beside the launcher. Choose **1** to return to PSVR2.12. Existing saves and profile choices are shared. Disable optional handling and graphics mods for a stock comparison.

In Windows PowerShell, run these commands separately from the folder containing the downloaded script. Substitute your actual launcher path.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Status -Launcher "D:\VR\GTAVXR.exe"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Install -Launcher "D:\VR\GTAVXR.exe"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Upstream -Launcher "D:\VR\GTAVXR.exe"
```

- **No internet or missing backup** — add `-UpstreamSource "D:\Stock\GTAVXR.exe"` pointing at an official 1.0.5 copy. If a backup fails verification, keep it separately and obtain a clean original.
- **Unrecognized launcher** — confirm the shortcut target. For a custom build, keep a separate copy and select the official 1.0.5 launcher. Unknown binaries are never patched.
- **Missing patch or old version shown** — use the new standalone EXE or downloaded PS1. The small script in the source tree is a build template. A disabled release ZIP in Mods can be removed.
- **Source and integrity** — the release assets include the installer sources, build instructions and SHA256SUMS.txt. Compare a download with `Get-FileHash -Algorithm SHA256 .\GTAVXR-PSVR2.12-Setup.exe`.

## Known limitations

The Autarch can still open the driver’s door slightly and hide the weapon when drawing. The extended VisualV mount covers selected effects and does not guarantee a match with desktop rendering.

## Reporting a problem

In Suite, open **Settings → Suite data → Open folder → sessions**. Choose the session matching the issue. Include the headset, runtime, GPU, DLSS settings and what was on screen. Share the matching `session.json`, `vr-settings.ini`, `native/native-runtime.log`, `native/native-stderr.log`, `native/native-stdout.log` and the latest `native/activation-*/xr.log` privately. Keep any crash dump for private follow-up.

One PSVR2.9 crash report showed TrafficMP calling ScriptHookVDotNet while enumerating vehicles. If your log shows the same stack, try disabling **All MP Vehicles in SP** for a comparison. This release does not address that crash.
