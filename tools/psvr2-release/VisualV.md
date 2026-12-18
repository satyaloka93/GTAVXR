# VisualV for GTAVXR PSVR2.12

## Optional VisualV 1.0.630

Install PSVR2.12 and finish Suite setup first. **Updating the launcher alone keeps the existing graphics card.** To get Extended VR, choose one of the following methods. The public release includes the importer and installer. Supply your own VisualV files.

1. **Import in Suite.** Open **Mods → Add mod**. Choose the intact **VisualV-1.0.630-GTAVXR-Extended.zip** or extract the author’s outer download and select the main **installation via modPackage → VisualV.oiv**. Enable **VisualV 1.0.630 (Extended VR)**. Turn off MVGA, VisualV (VR native) and any other VisualV import in that profile. DriveV can remain enabled.
2. **Guided setup.** Close GTA and Suite. Run **GTAVXR-VisualV-Setup.exe** from the full ZIP’s **optional/VisualV** folder. Check your profile. Use **Browse** to select the Extended ZIP or the main OIV, then **Install and enable**. Confirm replacement when upgrading. Leaving the file field blank with a card installed reuses that card. Setup deselects native MVGA and the older hybrid in the selected profile.

**Verify the card name in Mods.** Original textures is the previous 31-file pack. Extended VR replaces it under the same library ID, so all profiles using this card will see the new files. The older VR native hybrid is a separate card. Enable only one graphics pack in each profile.

**Rollback.** To use Original textures again, import your previous 31-file Original textures ZIP while still on PSVR2.12. Disable Extended VR before switching to an older launcher or upstream. The guided tool’s **Disable VisualV** option keeps the files in your library.

## Supported effects

The expanded mount has 55 files and four streamed texture dictionaries. It adds cloud settings and keyframes, the cloud archive, skydome, three lens flare profiles, water tuning, fire and lightning, blizzard mist, ambient occlusion settings, time of day, three additional timecycle modifier files, and underwater and seasonal weather. Of the 41 VisualV files, 40 are byte-for-byte originals. The fire settings keep all the same lines with the version moved to the top for Legacy. Nine retail files and five GTAVXR shaders remain. The mod leaves the player-switch camera, startup movie and nine shader model 4 replacements out. File support alone cannot establish visual parity with desktop GTA.

The launcher validates all file names, lengths and SHA-256 values before using the pack. It prepares a local copy of the supported GTAVXR runtime with matching graphics lengths. The session journal installs that copy for play and restores the original on exit or recovery. The retail GTA5.exe is unchanged. Upstream 1.0.5 does not support this card.

## Local tooling

Build VisualvSetup with Build-VisualvSetup.ps1 against the matching fork. Use `VisualvSetup.exe --launcher GTAVXR.exe --oiv VisualV.oiv --export VisualV-1.0.630-GTAVXR-Extended.zip` to produce a local ZIP. The legacy export without `--oiv` builds the hybrid. Never redistribute a generated pack or a local runtime.

Run Test-VisualvOriginal.cs against a clean fixture, passing a fresh directory, the original 1.0.5 SourceBaseline file, the v2 Original textures ZIP, the v1 legacy ZIP and optionally the v3 Extended ZIP. Pass the Extended ZIP as `--extended` to `verify-visualv-layout.py` for an independent source comparison. The test verifies import, preflight, the mount and streaming tables, recovery and switching. It does not run GTA. To confirm in-game, check startup and texture streaming during driving in different weather, then confirm normal exit and a subsequent launch.
