# GTAVXR 1.0.5 PSVR2.6

For GTA V Legacy Story Mode with PSVR2 Sense or Quest 3 Touch. This update builds on PSVR2.5 and includes its driving, bike fit, tracked phone and throttle controls.

## Changes since PSVR2.5

- **Physical melee.** With an empty hand, hold grip and trigger and swing. Vibration follows hand movement. A fast swing adds a swish and requests a breath cue. A detected hit adds impact audio and a stronger pulse on the striking hand. Some NPC reactions have produced intermittent feedback in headset tests.
- **Standing pedestrians.** Hand contact and wrist pulls now account for the direction of the pull and nearby body geometry. Standing NPCs can react to a pull. Contact distances and visible finger fit vary with the animation.
- **Two-hand weapons and flashlight.** The pistol and Tactical SMG have revised support-hand placement. With a flashlight fitted to a shotgun, hold your D-pad modifier and tilt the right stick right. Center it before toggling again. The toggle works with either trigger or grip selected for weapon support. Compact weapon poses still need broader headset coverage.
- **Sniper scopes.** Higher zoom steadies small hand movements and slows fine aiming corrections. Use the right stick up or down while scoped to compare zoom levels.
- **D-pad and protagonist selection.** Hold L3 and tilt the right stick to send a D-pad direction. For the story character wheel, hold Down until the wheel opens, keep the modifier held, point left for Michael, up for Franklin or right for Trevor, then release. Quest thumbrest shifting and the original two-stick gesture remain available.
- **CAS sharpening.** Open **Trainer → Settings → Graphics → CAS Sharpness**. Adjust the slider from 0% to 100%. Zero bypasses sharpening. The setting persists between launches and applies to the final world image for both eyes. The revised midrange has a stronger edge response. At 70% the final draw measured about 0.18 ms per eye on one RTX 4090 at 4016 × 4096 in an isolated GPU test.
- **Optional MVGA lighting.** The fork can mount GTA Legacy’s ambient-occlusion settings, restore three retail vehicle-lighting values including dashboard intensity, and keep MVGA’s original timecycle. The replacement files fit the sizes required by the 1.0.5 native loader. Individual vehicle dials still need visual verification.

## Install, upgrade or restore the port

1. Close GTA and GTAVXR Suite. Extract **GTAVXR-1.0.5-PSVR2.6.zip** to a folder and run **Switch-GTAVXR.bat**.
2. Select the **GTAVXR.exe** that your existing desktop shortcut opens if prompted. Check the displayed path, then choose **1. Use PSVR2 port**. The switcher accepts official 1.0.5 and the public PSVR2.1 through PSVR2.5 builds.
3. Open the same shortcut and choose your usual profile. The launcher carries the matching bridge, trainer and rider. CAS works independently of MVGA.
4. To go back, close GTA and the Suite, run this switcher again and choose **2. Restore upstream 1.0.5**. Keep the verified **GTAVXR.upstream-1.0.5.exe.bak** beside the launcher for offline switching.

## Optional MVGA setup

1. In Suite, open **Mods → Add mod** and select the original **Make Visuals Great Again 2.65 ZIP**. If the native **Make Visuals Great Again** card is already installed, use it. Enable that card in **Play → your profile → Mods**.
2. Close GTA and the Suite. In this release’s **optional/MVGA** folder, run **Enable-MVGA.cmd** and select your usual GTAVXR.exe. The tool reads your own GTA V Legacy update and imported mod, then saves the overlay for profiles that have MVGA enabled.
3. Start the port from your usual shortcut. To return to original MVGA lighting, close GTA and run **Restore-Original-MVGA.cmd**. To turn off the entire mod for one profile, clear its card in that profile.

## Checking graphics performance

For a comparison, keep SteamVR per-app resolution, DLSS level, weather and route fixed. The session’s native XR log lists the actual per-eye world render and output dimensions on the **EYE_CHAIN** line. In one PSVR2 run at SteamVR 100%, DLSS Performance rendered at 1696 × 1728 and reconstructed to 3400 × 3464 per eye. **WORLD_SHARPNESS** records the active world sharpening percentage. A matched parked-car test found similar performance with the original and updated MVGA lighting. Moving traffic and individual vehicles can give different results.
