# VisualV 1.0.630 for the 1.0.5 fork

## Already have the modified ZIP?

Select **Mods → Add mod → VisualV-1.0.630-GTAVXR-Original.zip** in PSVR2.10 and keep the ZIP intact. Enable **VisualV 1.0.630 (Original textures)** in the desired profile and disable all other VisualV and MVGA cards. The older **GTAVXR-native.zip** is a separate hybrid. The fork release ZIP installs the launcher and does not belong in Mods.

## Guided installation

Finish Suite setup once, close GTA and Suite and run **GTAVXR-VisualV-Setup.exe**. Confirm the library and game path, select a profile and choose the Original ZIP or the main VisualV.oiv. Click **Install and enable**. The tool verifies an existing card before reusing it. It deselects native MVGA and the older native VisualV in that profile. Clear any generic VisualV import yourself. **Disable VisualV** leaves the card available for later use.

## Using the original textures

Choose **Mods → Add mod** in the compatible launcher. Select the original `VisualV.oiv` from the VisualV 1.0.630 installation folder, or a locally generated `VisualV-1.0.630-GTAVXR-Original.zip`. The launcher reads the matching game files and GTAVXR shaders locally. You do not need MVGA. Use the main OIV, without the optional packages.

Enable **VisualV 1.0.630 (Original textures)** in the profile. Turn off **Make Visuals Great Again**, **VisualV (VR native)** and any older VisualV content import. DriveV can stay on. To go back, close GTA normally and disable the original-texture card. You can then select the previous graphics pack. Let Suite complete recovery after an interrupted session before changing launchers.

The existing `-gtavxrMvga` argument and `gtavxr_mvga147` directory name are part of GTAVXR's mount interface. To identify the selected assets, check the session's mod ID. The original-texture card is `visualv-1-630-original`. The earlier hybrid is `visualv-1-630-vr`.

## Coverage and limits

The pack includes 17 unchanged VisualV files, nine stock game files, and five GTAVXR shaders. It keeps VisualV's graphics.ytd and all 647 distinct modifiers in timecycle_mods_1.xml. It takes graphics_pc.ytd and fxweather.ytd from the base game. The 31-slot mount does not cover all VisualV effects. Clouds, skydome, lens flares, water tuning and timecycle_mods_2 through 4 are outside this version.

The launcher validates all file names, lengths and SHA-256 values before using the pack. It prepares a local copy of the supported GTAVXR runtime with matching graphics lengths. The session journal installs that copy for play and restores the original on exit or recovery. The retail GTA5.exe is unchanged. Upstream 1.0.5 does not support this card.

## Local tooling

Build VisualvSetup with Build-VisualvSetup.ps1 against the matching fork. Use `VisualvSetup.exe --launcher GTAVXR.exe --oiv VisualV.oiv --export VisualV-1.0.630-GTAVXR-Original.zip` to produce a local ZIP. The legacy export without `--oiv` builds the hybrid. Never redistribute a generated pack or a local runtime.

Run Test-VisualvOriginal.cs against a clean fixture, passing a fresh directory, the original 1.0.5 SourceBaseline file, the locally exported ZIP and the legacy ZIP. The test verifies import, preflight, the mount and streaming tables, recovery and switching. It does not run GTA. To confirm in-game, check startup and texture streaming during driving in different weather, then confirm normal exit and a subsequent launch.
