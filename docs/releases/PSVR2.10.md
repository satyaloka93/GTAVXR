# GTAVXR 1.0.5 PSVR2.10

For **GTA V Legacy Story Mode on Windows x64**, with PSVR2 Sense or Quest Touch through OpenXR.

## What changed since PSVR2.9

Open **VR Menu → Trainer → Settings → Graphics**. The same controls work on PSVR2 Sense and Quest Touch.

| Setting | What it does | Applies |
| --- | --- | --- |
| Sharpening Filter and Sharpness | CAS remains the default. Wide adds local contrast. Wide+ brings out larger details. Try Wide+ at 70% and reduce it if you see halos. Set strength to 0% to bypass sharpening. | Live |
| Stereo Batching | On by default. Sends both DLSS Super Resolution evaluations to the GPU together while preserving separate images and history for each eye. Turn it off to compare the same scene. | Live |
| Performance Overlay | Off by default. Select Left or Right for FPS, frame time, P95 frame time, GPU, DLSS+ and HUD timings. | Live |
| DLSS Super Resolution | Choose Off, Quality, Balanced, Performance or Ultra Performance. This updates the same profile setting the launcher uses. | Restart GTA |
| DLSS Preset | Auto leaves model selection to DLSS. J, K, L and M request a specific preset when Super Resolution is enabled. The driver or runtime may override it. | Restart GTA |

An asterisk marks a pending change. Exit GTA normally and relaunch the same profile to apply it. Neural Rendering keeps its separate setting. Batching automatically skips incompatible paths, including neural rendering and cutscenes. Performance gains depend on the scene and hardware.

**Timing and test pictures.** The overlay measures application frame intervals. At 90 Hz the budget is 11.11 ms. P95 shows the interval that 95% of frames meet or beat. GPU timings include queue waits. Use the compositor for reprojection totals. Session logs now distinguish gameplay, the radial wheel, Trainer and overlapping menus. **Settings → Take Test Picture (10s)** saves both world views after upscaling and sharpening, before separate OpenXR overlays, with output size, filter and strength.

**Story Mode.** A new correction projects the left-eye corkboard artwork into the matching right-eye view at the first Jewel Store briefing. It also covers the shared board rendering used in The Bureau Raid, The Merryweather Heist, The Paleto Score and The Big Score. Stereo tests passed on the software renderer and hardware DLSS. The actual briefings still need headset confirmation. Without the eye processing chain, correction is limited to close, frontal views and objects crossing the board can appear in the copied region. [Mission tracker](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.10/docs/STORY_MODE.md)

## Install or update

Close GTA and GTAVXR Suite first. If your last session was interrupted, reopen the current Suite, let it recover and close it. **Choose one installer.** All three install the same launcher. Keep your existing profile and shortcut.

| Download | When to use it |
| --- | --- |
| [Windows setup](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.10/GTAVXR-PSVR2.10-Setup.exe) | Recommended for most players. Double-click and choose **1** to install or upgrade, **2** for upstream, **3** to check the active build, or **4** to choose a different launcher explicitly. |
| [Full ZIP](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.10/GTAVXR-1.0.5-PSVR2.10.zip) | Includes the same setup EXE, BAT files, VisualV and MVGA installers, DriveV import, Sense helper and optional Cheeky DLL. Extract all into a folder you can keep. Run the setup EXE or **Install-GTAVXR.bat**. |
| [Portable PowerShell switcher](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.10/Switch-GTAVXR.ps1) | For script users. Replace the old script beside **Switch-GTAVXR.bat** and run that BAT, or use the commands below. Both standalone downloads carry their own patch and manifest. |

1. **Existing installation** — choose the **GTAVXR.exe** you normally launch. For multiple installations use setup option **4** and check the shortcut’s **Properties → Target**. Avoid GTA5.exe and GTAVXR_SourceBaseline.exe in the game folder. Direct upgrades cover official 1.0.5 and public PSVR2.1 through PSVR2.9.
2. **First installation** — if no launcher is found, select **2** at the separate location prompt to install under `%LOCALAPPDATA%\Programs\GTAVXR`. Setup can download and verify the official 1.0.5 launcher. Complete Suite setup for GTA V Legacy.
3. Look for **Verified launcher build: 1.0.5-psvr2.10**. Open the printed launcher path. Select your profile and **Play**. The trainer, bridge and companion load automatically. The full release ZIP belongs outside Suite’s Mods list.

## Optional VisualV 1.0.630

**Already have the modified ZIP?** In the PSVR2.10 launcher choose **Mods → Add mod** and select the **VisualV 1.0.630 Original textures ZIP** directly. Leave it zipped. Confirm that the card says **Original textures** before enabling it. In your profile disable **Make Visuals Great Again**, **VisualV (VR native)** and any older VisualV content import. Enable **VisualV 1.0.630 (Original textures)**. DriveV can stay enabled. This route needs no separate installer, OIV or MVGA pack.

**Starting with the author's download?** Extract the outer VisualV 1.0.630 download. Select the main **installation via modPackage → VisualV.oiv** using **Mods → Add mod**, then enable the same card. Skip optional OIV packages. Suite builds the pack locally.

**Prefer guided setup?** Close GTA and Suite. Run [GTAVXR-VisualV-Setup.exe](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.10/GTAVXR-VisualV-Setup.exe) or the copy under **optional → VisualV**. Confirm the detected library and game folder, pick your profile, then browse to the modified ZIP or original OIV and click **Install and enable**. Setup reuses an existing card. It turns off native MVGA and the older native VisualV card in that profile. Clear any generic VisualV import manually. **Disable VisualV** leaves the card installed.

VisualV and MVGA share a graphics slot. Use one per profile. The older **GTAVXR-native.zip** is the hybrid pack. The **Original** pack includes VisualV’s graphics.ytd and 647 modifiers from timecycle_mods_1.xml. Clouds, skydome, lens flares, water tuning and timecycle_mods_2 through 4 remain outside this integration. The existing MVGA folder name in logs is normal. The release provides the import tools. Original mod and game assets stay local.

## Other optional components

- **MVGA 2.65** — run [GTAVXR-MVGA-Setup.exe](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.10/GTAVXR-MVGA-Setup.exe) after closing GTA and Suite. Reuse the existing card or select **Make Visuals Great Again - v2.65.zip**. Choose your profile and **Install and enable**. This deselects native VisualV there. The lighting adjustment affects all MVGA profiles. **Restore lighting** undoes it. The graphics installers support libraries and games on separate drives.
- **DriveV 7.5** — import **optional/DriveV-7.5-GTAVXR.zip** through **Mods → Add mod** and enable DriveV. The small import downloads the verified archive. For offline use select the original **6b9a30-DriveV 7.5.zip**. Existing users can keep their selection.
- **Sense haptics** — with SteamVR, PSVR2 Toolkit and Sense controllers connected, run **optional/GTAVXR-Sense-Bridge.exe**. Close it to resume standard OpenXR feedback. Quest uses OpenXR. Cheeky is optional.

## Restore upstream or troubleshoot

Disable fork-only graphics in your profile first. Close GTA and Suite, then use **2** in the same setup EXE or **Switch-GTAVXR.bat**. Keep **GTAVXR.upstream-1.0.5.exe.bak** beside the launcher. Choose **1** to return to PSVR2.10. Existing saves and profile choices are shared. Disable optional handling and graphics mods for a stock comparison.

In Windows PowerShell, run these commands separately from the folder containing the downloaded script. Substitute your actual launcher path.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Status -Launcher "D:\VR\GTAVXR.exe"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Install -Launcher "D:\VR\GTAVXR.exe"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Upstream -Launcher "D:\VR\GTAVXR.exe"
```

- **No internet or missing backup** — add `-UpstreamSource "D:\Stock\GTAVXR.exe"` pointing at an official 1.0.5 copy. If a backup fails verification, keep it separately and obtain a clean original.
- **Unrecognized launcher** — confirm the shortcut target. For a custom build, keep a separate copy and select the official 1.0.5 launcher. Unknown binaries are never patched.
- **Missing patch or old version shown** — use the new standalone EXE or downloaded PS1. The small script in the source tree is a build template. A disabled release ZIP in Mods can be removed.
- **Source and integrity** — the release assets include the installer sources, build instructions and SHA256SUMS.txt. Compare a download with `Get-FileHash -Algorithm SHA256 .\GTAVXR-PSVR2.10-Setup.exe`.

## Reporting a problem

In Suite, open **Settings → Suite data → Open folder → sessions**. Choose the session matching the issue. Include the headset, runtime, GPU, DLSS settings and what was on screen. Share the matching `session.json`, `vr-settings.ini`, `native/native-runtime.log`, `native/native-stderr.log`, `native/native-stdout.log` and the latest `native/activation-*/xr.log` privately. Keep any crash dump for private follow-up.

One PSVR2.9 crash report showed TrafficMP calling ScriptHookVDotNet while enumerating vehicles. If your log shows the same stack, try disabling **All MP Vehicles in SP** for a comparison. This release does not address that crash.
