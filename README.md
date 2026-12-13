<p align="center">
  <img src="code/suite/resources/embedded/logo.png" width="420" alt="GTAVXR by LVL logo">
</p>

# GTAVXR by LVL

Play GTA V Legacy Story Mode in VR with native stereoscopic rendering, six-degree-of-freedom tracking, motion controls, full-body IK, physical interaction, and cockpit controls.

[Download GTAVXR](https://github.com/LVL-VR/GTAVXR/releases/latest) · [Install, update or remove](docs/INSTALLATION.md) · [VR controls](docs/VR_CONTROLS.md)

## PSVR2 fork for GTAVXR 1.0.5

Use the Windows switcher to try the driving update on PSVR2 Sense or Quest 3 with your existing Suite profile. It adds toggle grips, motorcycle and bicycle rider fit, per-hand engine feedback, and left-stick throttle while aiming or using the phone. The phone appears in the tracked hand on motorcycles and bicycles. The same switcher restores upstream. [Download the PSVR2 release](https://github.com/satyaloka93/GTAVXR/releases/tag/v1.0.5-psvr2.8) · [Install and ride](docs/PSVR2.md)

PSVR2.8 adds body-relative walking and standing turns, compact weapon poses, manual reload feedback, optional Sense trigger effects, and an automatic installer. [Changes and setup](docs/releases/PSVR2.8.md)

PSVR2.8 includes an optional [MVGA installer](https://github.com/satyaloka93/GTAVXR/releases/download/v1.0.5-psvr2.8/GTAVXR-MVGA-Setup.exe). It finds moved libraries and imports the original 2.65 ZIP or reuses an existing card. [Setup and restore instructions](tools/psvr2-release/MVGA-README.md)

PSVR2.7 adds an optional DriveV 7.5 Legacy handling import for cars and bikes. [DriveV setup and rollback](docs/releases/PSVR2.7.md)

PSVR2.6 adds physical contact feedback, scoped aiming stabilization, D-pad fixes, per-eye sharpening and optional MVGA lighting. [Changes and instructions](docs/releases/PSVR2.6.md)

For mod developers, the field guide covers seated body IK, wheel pickup, steering, and how to verify the rendered result. [VR porting field guide](.okf/porting/index.md)

## Start here

- **First installation.** Use the GTA V Legacy folder containing **GTA5.exe**. Install from the Suite, select the OpenXR runtime for your connection, and choose a Story save. For your first VR session, start at **Franklin and Lamar** or later. [Installation](docs/INSTALLATION.md) · [First session](docs/FIRST_SESSION.md)
- **Updating.** Open the new launcher with your existing Suite library and use **Update GTAVXR**. Your profile, saves and settings are available from that library. [Update and keep your data](docs/INSTALLATION.md#update-and-keep-your-data)
- **Open the VR menu.** With SteamVR, center both sticks, click **L3 + R3** and release both. **F9** is the default keyboard shortcut for SteamVR. With other runtimes, use **Menu** on the left controller. [Menu controls](docs/VR_CONTROLS.md#open-the-vr-menu-and-recenter)
- **Story Mode workarounds.** With the GTA window focused, **F10** switches between VR and flatscreen. Use it for a mission step that needs standard controls, including the first switch to Trevor in North Yankton. The first-session guide walks through that step and explains how to close the game from the Suite. [First session](docs/FIRST_SESSION.md)

## Guides

| What you want to do | Guide |
| --- | --- |
| Choose a headset runtime and check tested setups | [Compatibility](docs/COMPATIBILITY.md) |
| Set up the Suite, manage profiles and select a save | [Suite](docs/SUITE.md) · [Profiles and saves](docs/SAVES.md) |
| Move, drive, fly, use weapons or remap controls | [VR controls](docs/VR_CONTROLS.md) |
| Change cutscene camera, place subtitles, adjust calibration or use the Trainer | [VR menu and Trainer](docs/VR_MENU.md) |
| Import, configure or troubleshoot mods and scripts | [Mods](docs/MODS.md) |
| Configure DLSS, Neural Rendering or OFXR | [Graphics](docs/GRAPHICS.md) |
| Work around a known issue or report a problem | [Known issues](docs/KNOWN_ISSUES.md) · [Troubleshooting](docs/TROUBLESHOOTING.md) |

[Changelog](CHANGELOG.md) · [Public source components](docs/SOURCE_CODE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
