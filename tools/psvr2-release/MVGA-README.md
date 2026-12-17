# Optional MVGA setup for GTAVXR PSVR2.11

This installer works with GTA V Legacy Story Mode on Windows and the PSVR2.11 fork, including Quest through OpenXR. Skip it if you do not want Make Visuals Great Again (MVGA).

Enabling MVGA clears the two native VisualV selections in that profile. Disable any other graphics imports manually.

## What you need

- Finish GTAVXR 1.0.5 setup, switch to PSVR2.11 and open Suite once to create or select a profile.
- If Suite already has the native **Make Visuals Great Again** card, no archive is needed.
- Otherwise, obtain **Make Visuals Great Again - v2.65.zip** separately. Keep it zipped. The installer contains no MVGA or Rockstar assets and does not download the mod. The original README designates Darkmyre as the host and requires permission to redistribute. We could not verify a working author download. If you do not have a copy, skip this optional step. All other PSVR2.11 features work without it.

## Install

1. Close GTA and GTAVXR Suite. Double-click **GTAVXR-MVGA-Setup.exe**. The standalone download and the copy in **optional/MVGA** are identical. If you have the older CMD files, use the new EXE instead.
2. If asked, select the **GTAVXR.exe** your usual shortcut opens. To find it, right-click the shortcut, choose **Properties**, and check **Target**. Selecting GTA5.exe or the switcher will not work.
3. Check the displayed Suite library and GTA V Legacy folders. They can be on different drives. Choose the profile that should use MVGA. If the library drive is disconnected, reconnect it before opening setup.
4. If the card is missing, setup checks its own folder, Downloads and the GTAMODS folder inside Downloads for the original filename. Use **Browse** for a ZIP anywhere else, or drag the ZIP onto the EXE. Select the whole MVGA archive. The inner OIV and the GTAVXR release ZIP are the wrong files.
5. Click **Install and enable**. After the confirmation, open your normal shortcut. Under **Play → your profile → Mods**, check that **Make Visuals Great Again** is enabled.

Setup imports or reuses the 31 native resources and builds the lighting adjustments from your local Legacy update. It keeps MVGA's timecycle and restores retail ambient occlusion and selected vehicle lighting values, including dashboard intensity. It does not edit game archives, create profiles, install ReShade or change your DLSS settings. No OpenIV or administrator access is required.

## Restore or disable

- **Restore lighting** in the installer removes the fork's lighting adjustments across the library. The original MVGA card and all profile selections stay in place.
- To turn off MVGA for just one profile, clear **Make Visuals Great Again** in that profile's **Mods** tab. Other profiles are unaffected.
- Setup enables the card only in your chosen profile. The lighting adjustments apply to every profile that already uses MVGA. Re-running setup reuses the existing card.

## Troubleshooting

- **Wrong ZIP** means the installer could not verify the original 2.65 package. It accepts a repack only if it contains the exact supported OIV. The original ZIP SHA-256 is `5ED85D065A68584353C3E42F1DC67928584CBEA22A822E45EAE57FD24B0A8C0C`.
- **Missing game or profile** means you should complete Suite setup and select the Legacy game folder before opening this tool again.
- **Upstream active** means you need to use the switcher to select PSVR2.11. Setup never switches launchers. Only approve a custom development launcher if you trust the build.
- **Success but no visual change** means you should first verify the same profile is active in the fork. Open setup again and check for **enabled** and **configured**.
