# GTAVXR 1.0.5 PSVR2.9

For **GTA V Legacy Story Mode on Windows x64**, with PSVR2 Sense or Quest Touch through OpenXR.

## Install or update

Close GTA and GTAVXR Suite first. If your last session was interrupted, reopen the current Suite, let it recover and close it. **Choose one installer.** All three install the same launcher. Keep your existing profile and shortcut.

| Download | When to use it |
| --- | --- |
| [Windows setup](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.9/GTAVXR-PSVR2.9-Setup.exe) | Recommended for most players. Double-click and choose **1** to install or upgrade, **2** for upstream, **3** to check the active build, or **4** to choose a different launcher explicitly. |
| [Full ZIP](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.9/GTAVXR-1.0.5-PSVR2.9.zip) | Includes the same setup EXE, BAT files, VisualV and MVGA installers, DriveV import, Sense helper and optional Cheeky DLL. Extract all into a folder you can keep. Run the setup EXE or **Install-GTAVXR.bat**. |
| [Portable PowerShell switcher](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.9/Switch-GTAVXR.ps1) | For script users. Replace the old script beside **Switch-GTAVXR.bat** and run that BAT, or use the commands below. Both standalone downloads carry their own patch and manifest. |

1. **Existing installation** — choose the **GTAVXR.exe** you normally launch. For multiple installations use setup option **4** and check the shortcut’s **Properties → Target**. Avoid GTA5.exe and GTAVXR_SourceBaseline.exe in the game folder. Direct upgrades cover official 1.0.5 and public PSVR2.1 through PSVR2.8.
2. **First installation** — if no launcher is found, select **2** at the separate location prompt to install under `%LOCALAPPDATA%\Programs\GTAVXR`. Setup can download and verify the official 1.0.5 launcher. Complete Suite setup for GTA V Legacy.
3. Look for **Verified launcher build: 1.0.5-psvr2.9**. Open the printed launcher path. Select your profile and **Play**. The trainer, bridge and companion load automatically. The full release ZIP belongs outside Suite’s Mods list.

## Optional VisualV 1.0.630

**Already have the modified ZIP?** In the PSVR2.9 launcher choose **Mods → Add mod** and select **VisualV-1.0.630-GTAVXR-Original.zip** directly. Leave it zipped. In your profile disable **Make Visuals Great Again**, **VisualV (VR native)** and any older VisualV content import. Enable **VisualV 1.0.630 (Original textures)**. DriveV can stay enabled. This route needs no separate installer, OIV or MVGA pack.

**Starting with the author's download?** Extract the outer VisualV 1.0.630 download. Select the main **installation via modPackage → VisualV.oiv** using **Mods → Add mod**, then enable the same card. Skip optional OIV packages. Suite builds the pack locally.

**Prefer guided setup?** Close GTA and Suite. Run [GTAVXR-VisualV-Setup.exe](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.9/GTAVXR-VisualV-Setup.exe) or the copy under **optional → VisualV**. Confirm the detected library and game folder, pick your profile, then browse to the modified ZIP or original OIV and click **Install and enable**. Setup reuses an existing card. It turns off native MVGA and the older native VisualV card in that profile. Clear any generic VisualV import manually. **Disable VisualV** leaves the card installed.

VisualV and MVGA share a graphics slot. Use one per profile. The older **GTAVXR-native.zip** is the hybrid pack. The **Original** pack includes VisualV’s graphics.ytd and 647 modifiers from timecycle_mods_1.xml. Clouds, skydome, lens flares, water tuning and timecycle_mods_2 through 4 remain outside this integration. The existing MVGA folder name in logs is normal. The release provides the import tools. Original mod and game assets stay local.

## Other optional components

- **MVGA 2.65** — run [GTAVXR-MVGA-Setup.exe](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.9/GTAVXR-MVGA-Setup.exe) after closing GTA and Suite. Reuse the existing card or select **Make Visuals Great Again - v2.65.zip**. Choose your profile and **Install and enable**. This deselects native VisualV there. The lighting adjustment affects all MVGA profiles. **Restore lighting** undoes it. The graphics installers support libraries and games on separate drives.
- **DriveV 7.5** — import **optional/DriveV-7.5-GTAVXR.zip** through **Mods → Add mod** and enable DriveV. The small import downloads the verified archive. For offline use select the original **6b9a30-DriveV 7.5.zip**. Existing users can keep their selection.
- **Sense haptics** — with SteamVR, PSVR2 Toolkit and Sense controllers connected, run **optional/GTAVXR-Sense-Bridge.exe**. Close it to resume standard OpenXR feedback. Quest uses OpenXR. Cheeky is optional.

## Changes since PSVR2.8

### Sniper scope and VR image stability

- **Zoom smoothing.** The view now settles more gradually as the controllers move. Higher magnification adds more smoothing to reduce visible hand jitter. Both hands use the same timing, and a brief frame stall no longer amplifies a single noisy tracking sample.
- **Centering and alignment.** The circular view stays centered in the headset. Entering the scope now follows the direction of the in-game model more closely, reducing the initial pull to the left and unwanted tilt.
- **Flicker and tearing.** Fixed intermittent flashes of an older image during lateral movement at both low and high zoom. A headset retest confirmed that the flashing and tearing were gone. The scripted camera transitions in Three’s Company and By the Book remain separate open issues.

### Manual reloads and vehicle input

- **Sniper rifle.** Improved hand detection during the VR reload animation and fixed a state that could leave the yellow interaction highlight stuck after the animation started.
- **MG, Combat MG and Combat MG Mk II.** Updated hand proximity detection and the timing of the animated cover and interaction highlights. The changes address the cover closing early and the interaction getting stuck between animation stages. The standard MG still needs a longer in-game retest.
- **Launcher reloads (experimental).** Updated how the VR interaction recognizes and retains a placement gesture. Offline tests passed. In-headset verification of the latest revision is still pending.
- **Vehicle passengers.** Fixed an input issue that could slow or interrupt repeated actions after a reload or a character switch in Marriage Counseling. The update also clears vehicle-specific input when returning to on-foot play.

### Story Mode, movement and tools

- **Story Mode** — passenger and character handoffs, the Prologue Trevor prompt, mission results input, ladder approaches, camera glasses and Paparazzo video. Left stick up/down zooms and the right stick frames the view. Scripted interactions now account for movement of the character, with tracking recovery after control returns.
- **Body-relative walking.** Looking to the side has less influence on your walking direction. The game compares headset and controller movement to distinguish a glance from a physical turn and recover from a drifting heading.
- **Trainer.** Added experimental throw-mode settings and an optional arc display. Mission-specific interactions still need further testing.
- **Driving diagnostics** — select **Trainer → Settings → Driving Diagnostics (30s)** and reproduce the issue. Select again during recording to mark a moment. The session’s **native** folder contains a **driving-*.csv** with headset, controller, steering and frame timing information.
- **Graphics and installation** — Original textures VisualV import, separate graphics installers, direct PSVR2.8 upgrades and a self-contained switcher. The installer verifies hashes and preserves an official backup.

**Story Mode coverage is partial.** Some scripted views in Nervous Ron, Three’s Company and By the Book, Yoga prompts and lingering showroom displacement remain open. Later heists need more checkpoint reports. See the [mission tracker](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.9/docs/STORY_MODE.md) before reporting a problem. Include mission, approach, checkpoint, controller and what happened when regular control returned. F10 toggles flatscreen for a blocked step.

## Restore upstream or troubleshoot

Disable fork-only graphics in your profile first. Close GTA and Suite, then use **2** in the same setup EXE or **Switch-GTAVXR.bat**. Keep **GTAVXR.upstream-1.0.5.exe.bak** beside the launcher. Choose **1** to return to PSVR2.9. Existing saves and profile choices are shared. Disable optional handling and graphics mods for a stock comparison.

In Windows PowerShell, run these commands separately from the folder containing the downloaded script. Substitute your actual launcher path.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Status -Launcher "D:\VR\GTAVXR.exe"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Install -Launcher "D:\VR\GTAVXR.exe"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Switch-GTAVXR.ps1 -Mode Upstream -Launcher "D:\VR\GTAVXR.exe"
```

- **No internet or missing backup** — add `-UpstreamSource "D:\Stock\GTAVXR.exe"` pointing at an official 1.0.5 copy. If a backup fails verification, keep it separately and obtain a clean original.
- **Unrecognized launcher** — confirm the shortcut target. For a custom build, keep a separate copy and select the official 1.0.5 launcher. Unknown binaries are never patched.
- **Missing patch or old version shown** — use the new standalone EXE or downloaded PS1. The small script in the source tree is a build template. A disabled release ZIP in Mods can be removed.
- **Source and integrity** — the release assets include the installer sources, build instructions and SHA256SUMS.txt. Compare a download with `Get-FileHash -Algorithm SHA256 .\GTAVXR-PSVR2.9-Setup.exe`.
