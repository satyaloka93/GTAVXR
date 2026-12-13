# GTAVXR 1.0.5 PSVR2.8

For GTA V Legacy Story Mode on Windows with PSVR2 Sense or Quest Touch through OpenXR.

### Which download should I use?

Close GTA and GTAVXR Suite first. Both switchers install the same PSVR2.8 launcher and can restore official upstream 1.0.5.

- **[Standalone Windows setup EXE](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/GTAVXR-PSVR2.8-Setup.exe)** is the easiest choice for most players. Double-click it. Choose **1** to install or update, **2** to restore upstream, **3** to check the active launcher, or **4** to pick a different launcher. It carries its own patch.
- **[Portable PowerShell switcher](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/Switch-GTAVXR.ps1)** is for existing switcher users or anyone who wants a script they can inspect or automate. Replace the old `Switch-GTAVXR.ps1` beside your `Switch-GTAVXR.bat` and run the BAT as usual. The updated script also runs on its own and works with missing or mismatched delta and manifest files. To install directly from Windows PowerShell in the download folder:
  ```powershell
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\Switch-GTAVXR.ps1" -Mode Install
  ```
  Use `-Mode Status` to check the build or `-Mode Upstream` to switch back. Add `-Launcher "D:\VR\GTAVXR.exe"` to target a particular installation.
- **[Full ZIP](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/GTAVXR-1.0.5-PSVR2.8.zip)** includes the optional Sense haptics helper, DriveV importer, MVGA installer and Cheeky DLL. Extract it to access those extras. For the hardened installer, use either standalone download above.
- **[Optional MVGA installer](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/GTAVXR-MVGA-Setup.exe)** sets up Make Visuals Great Again 2.65 after PSVR2.8 is installed. If you already have PSVR2.8, this is the only new EXE you need. [MVGA installer source](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/GTAVXR-MVGA-Setup-Source.zip)
- **[Launcher installer source and build inputs](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/GTAVXR-PSVR2.8-Setup-Source.zip)** includes the C# wrapper, PowerShell scripts, patch, manifest and Windows build instructions.

After switching, open the exact **GTAVXR.exe** path printed with the verified build. The fork runs through that launcher. A disabled PSVR2 release ZIP under **Mods** can stay disabled.

## Install or upgrade using the full ZIP

1. Close GTA and GTAVXR Suite. Extract the entire ZIP into a folder you can keep.
2. Double-click **Install-GTAVXR.bat**. The installer recognizes the official 1.0.5 launcher and public PSVR2.1 through PSVR2.7. It checks the launcher next to the installer, the saved selection, the standard Suite location, and the usual PSVR2 desktop shortcut. Check the launcher path printed in the console.
3. If prompted for a portable installation, select the **GTAVXR.exe** in your usual shortcut’s **Properties → Target**. For a fresh installation, choose **2** when offered. The installer obtains the official upstream launcher if needed, checks its SHA-256, and builds PSVR2.8 locally.
4. Open your usual shortcut and profile. For a fresh installation, open the **GTAVXR.exe** at the path printed by the installer and complete Suite setup for your copy of GTA V Legacy. The launcher supplies the bridge, trainer and rider during play. An external crouch or bike mod ZIP is unnecessary.

## Switch back or try the fork again

Close GTA and Suite, run **Switch-GTAVXR.bat**, and choose **2** for upstream 1.0.5 or **1** for PSVR2.8. Both choices use the same launcher path and shortcut. Keep the extracted switcher folder and the verified **GTAVXR.upstream-1.0.5.exe.bak** beside your launcher. Disable optional profile mods such as DriveV before an upstream comparison if you want stock handling.

For a particular portable installation, the commands below explicitly select the launcher. Replace the example path with the target of your shortcut.

```bat
Switch-GTAVXR.bat -Mode Install -Launcher "D:\VR\GTAVXR.exe"
Switch-GTAVXR.bat -Mode Status -Launcher "D:\VR\GTAVXR.exe"
Switch-GTAVXR.bat -Mode Upstream -Launcher "D:\VR\GTAVXR.exe"
```

## Changes since PSVR2.7

- **Body-relative walking and standing turns.** Enable **Trainer → Settings → Body-relative on foot**. It defaults to Off for new users. Look around while walking, or turn your shoulders with your hands to rotate the avatar. When a forward walk drifts, sustained agreement between the headset and both controllers helps recover the bearing. Standing pivots respond faster when both hands move with the turn.
- **Body and hand IK.** Adjustments cover on-foot elbow and knee poses, motorcycle arms, and hand contact on walls and tabletops. Finger contact uses local surface estimates. Mesh shape and tracking can still affect the visible fit.
- **Two-handed support.** Compact weapons can acquire support near the firing hand. Pistols use a support wrap. The Machine Pistol uses pistol-style aim, and the Mini and Tactical SMGs fit their support fingers to the receiver. Use your configured support input. Test pictures include weapon, movement and compact-support context.
- **Manual reloads.** Choose realistic reloads for the desired weapon families in the VR settings. Slide and bolt pickup has a wider reach. Manual chambering uses GTA reload audio for mapped weapons. Rifle magazine swaps add removal and insertion sounds and a reload-hand click. With reload help glow enabled, rifles can show a yellow guide near the magazine or chamber. The Tactical SMG uses its retail reload set. Manual sniper bolts have firmer rear and down stops.
- **Melee and controls.** Weapon-specific melee swing and contact cues, haptic tuning, bat and nightstick audio work, and Stun Rod wrist handling. Updates also address on-foot jump and crouch with a weapon drawn and brake input triggering right-hand aim.
- **Optional PSVR2 Sense effects.** With SteamVR, PSVR2 Toolkit and connected Sense controllers, start **optional\GTAVXR-Sense-Bridge.exe**. Look for **GTA haptics connected.** Effects include firing-trigger resistance, automatic and shotgun recoil, progressive brake resistance, and gear-change feedback. Closing the helper returns output to standard OpenXR haptics. Quest uses standard OpenXR. See **optional\Sense-Bridge-README.md**.

## Optional DriveV and graphics components

For DriveV, use **Mods → Add mod** and select the included **optional\DriveV-7.5-GTAVXR.zip** as a ZIP. Enable DriveV under your profile’s Mods. The small import file fetches the original 7.5 archive and checks its hash. For offline import, select the original **6b9a30-DriveV 7.5.zip** instead. Existing DriveV profiles can keep their current selection.

The full ZIP also includes the optional Cheeky OpenXR DLL. Movement and hand tracking work without these extras.

### Optional MVGA lighting

**Already using MVGA?** Setup reuses your existing native card. Otherwise, bring your own **Make Visuals Great Again - v2.65.zip**. The author requires permission to redistribute the mod. We could not verify a working author download, so the installer does not bundle or fetch the archive. You can skip MVGA entirely.

1. Switch to PSVR2.8, open Suite once to set up a profile, then close GTA and Suite.
2. Run **[GTAVXR-MVGA-Setup.exe](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/GTAVXR-MVGA-Setup.exe)** or the identical copy in **optional/MVGA** inside the updated full ZIP. This replaces the old CMD workflow. If prompted, select **GTAVXR.exe** from your usual shortcut's **Properties → Target**.
3. Confirm the detected Suite library and GTA V Legacy folder. Choose your profile. If the original ZIP is not detected, click **Browse** or drop the whole ZIP onto the installer EXE. Keep it zipped. Do not select the inner OIV or the GTAVXR ZIP.
4. Click **Install and enable**, wait for confirmation, then open **Play → your profile → Mods** to verify **Make Visuals Great Again** is enabled.

The library, launcher, game and ZIP can be on different local drives. Setup enables the card for the selected profile. The VR lighting applies to all profiles already using MVGA. **Restore lighting** returns to original MVGA lighting without disabling the card. To disable MVGA for one profile, clear its card in **Mods**. No OpenIV or game archive edits are required.
