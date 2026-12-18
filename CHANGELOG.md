# GTAVXR changelog

## 1.0.5-psvr2.12

- **Stereo thunder** follows the bass in GTA’s left and right audio channels on foot and while driving. Quiet rolls fade, louder cracks build and the hands can feel different levels. GTA mixes multiple sounds together, so other bass can contribute. During thunderstorms the port suppresses generic gamepad rumble to avoid repeating pulses.
- **Optional rain taps** use a connected PSVR2 Sense bridge on foot and on exposed, gripped handlebars. They respond to rain intensity and shelter. The strength slider now gives more range above 100%.
- **Vehicle feedback** pauses road vibration in the air and adds an impact and softer rebound on landing. Engine, road and landing signals use gripped hands. Losing the bridge returns driving feedback to OpenXR at the same requested strength. A playing radio switches to RPM feedback to keep music out of the motors.
- **One Haptics page** under **VR Settings → Haptics** holds strength, Vehicle Rumble, Weather Haptics and PSVR2 Rain Taps. Turn off Rain Taps to keep thunder alone. Turning off Weather Haptics disables both effects and uses RPM during storms.
- **VisualV 1.0.630 (Extended VR)** expands support from 31 to 55 files, with cloud textures, skydome, lens flares, water, fire, lightning and additional timecycles. The importer fixes the fire settings header for Legacy. Trainer now handles a missing camera view when changing cloud types or using Reset.
- **Installer updates** let you upgrade from PSVR2.11 and replace an existing VisualV Original textures card with Extended VR. Existing PSVR2.11 Sense Bridge users can keep the same executable.

[Install, upgrade or restore upstream](docs/releases/PSVR2.12.md)

## 1.0.5-psvr2.11

- **Motorcycles and bicycles.** One attached hand now steers the bars while the other can aim. With a weapon drawn, stick forward controls throttle. Release both bars to steer with the stick. Grip transitions establish a fresh neutral. Bike hand tracking near the bars and rider torso alignment while drawing on motorcycles have also been adjusted.
- **Small steering movements.** In Trainer’s driving settings, raise **Bike Steering Deadzone Compensation** if small turns feel sluggish. Start at 50%. The default is 0%. It boosts the response outside the neutral band while preserving maximum steering.
- **Driving reports.** Choose **VR Menu → Trainer → Settings → Driving Diagnostics (30s)**, close Trainer and reproduce the issue. In Suite open **Settings → Suite data → Open folder → sessions**, then the latest session’s **native** folder. Share **driving-*.csv**. It records headset, controller profile and frame timing alongside grip retention, hand height relative to the headset, draw state and deadzone compensation.
- **Weapon wheel and vehicle draws.** Cycling within the same wheel category on foot now keeps the highlighted selection. Improved the handoff on wheel release and checks for the selected weapon and visible model when switching in cars and on bikes. **Known issue:** drawing in the Autarch can still move the driver’s door and leave the weapon invisible.
- **Sniper scope.** **VR Menu → Trainer → Settings → High-Zoom Scope Stabilization** applies live in 10% steps. At 0% the original response is preserved. Higher values slow fine corrections across the magnified range. In a 90 Hz replay at a zoom recorded in the headset, a two-degree correction reached halfway in 144 ms at 0% and 389 ms at 100%.
- **Original railgun.** With reserve ammo available after a shot, grab the load lever, pull it fully back and release to chamber the next round. Its clip holds one round. The session’s **native/railgun-reload.log** records lever, chamber and ammo state for troubleshooting.
- Updated the standalone EXE, the portable PowerShell switcher and both optional graphics installers for .11. [Install, upgrade or restore upstream](docs/releases/PSVR2.11.md)

## 1.0.5-psvr2.10

- Added Wide and Wide+ sharpening alongside CAS. Test pictures now capture both eyes after upscaling and sharpening.
- Added per-profile DLSS Super Resolution and model preset controls in Trainer. Restart GTA to apply either change.
- Enabled stereo batching for compatible DLSS gameplay. Each eye keeps its own image and history. The new Graphics toggle takes effect immediately.
- Added a live performance overlay and separate timing reports for gameplay, the wheel and Trainer.
- Added a stereo correction for heist planning boards. The player confirmed that the first Jewel Store briefing now shows the artwork in both eyes on PSVR2 via SteamVR.
- Added direct PSVR2.9 upgrades to the standalone setup and portable switcher. Rebuilt both optional graphics installers.

## 1.0.5-psvr2.9

- **Sniper scope** — added stronger smoothing at higher zoom, centered the view, reduced the leftward shift on entry and fixed intermittent flicker and tearing during movement.
- **Manual reloads** — improved VR hand detection, animation timing and stuck interaction highlights for the sniper rifle, MG, Combat MG and Combat MG Mk II. Launcher reload changes remain experimental.
- **Passenger controls and movement** — corrected stalled input after reloads and character changes in Marriage Counseling, improved control restoration on foot and reduced drift during body-relative walking.
- Added VisualV 1.0.630 Original textures import from the GTAVXR ZIP or original OIV. Updated standalone switchers and both optional graphics installers.
- Improved Story Mode character selection, scripted animation tracking, passenger transitions, camera zoom, input recovery and VR presentation. Added 30-second driving diagnostics. [Install and restore](docs/releases/PSVR2.9.md) · [Mission status](docs/STORY_MODE.md)

## 1.0.5-psvr2.8

- Added body-relative walking and standing turns, revised compact support poses, manual reload audio and rifle feedback, and optional PSVR2 Sense trigger effects. The Windows installer supports fresh installs, upgrades, and switching back to upstream. [Setup and full changes](docs/releases/PSVR2.8.md)

## 1.0.5-psvr2.7

- Added optional DriveV 7.5 Legacy handling for cars and bikes, single-ZIP import, and direct switcher upgrades from PSVR2.6. [Installation and rollback](docs/releases/PSVR2.7.md)

## 1.0.5-psvr2.6

- Added zoom-dependent scope stabilization, revised compact weapon support poses, and fixed shifted flashlight input while holding a support grip.
- Added movement and impact feedback for physical melee, updated standing pedestrian contact, and restored L3 plus right-stick D-pad and character selection.
- Added adjustable per-eye CAS sharpening and an optional MVGA 2.65 lighting and ambient-occlusion update. [Changes, installation and rollback](docs/releases/PSVR2.6.md)

## 1.0.5-psvr2.5

- The native phone appears in the tracked right hand while riding a motorcycle or bicycle. Stowing it releases the hand for riding controls.
- With **Stick throttle while aiming** enabled, the left stick accelerates or brakes during phone use in cars and on motorcycles. On bicycles, forward pedals and back applies the rear brake while the right stick navigates the phone. Incoming calls use the same driving input.
- Bicycle pedaling with the phone open was verified on PSVR2 Sense and Quest 3 Touch. The Windows switcher supports direct upgrades from PSVR2.1 through PSVR2.4. [Release notes and installation](docs/releases/PSVR2.5.md)

## 1.0.5-psvr2.4

- PSVR2 Sense car grips now use the rendered palm to select the contact point on supported wheels. Reach for nine and three or ten and two to choose the grip.
- Two-hand steering on Sense now follows the rotation between the controllers. This fixes a reversed steering response when returning from full lock with an offset wheel center.
- The Windows switcher upgrades PSVR2.3 directly and restores upstream 1.0.5. [Download and controls](docs/releases/PSVR2.4.md)

## 1.0.5-psvr2.3

Upstream 1.0.5 already supports hold-to-grip cockpit steering, handlebar attachment, road feedback and drive-by aiming. This release builds on those controls.

- Car grips follow the point where each hand grabs the rim, including nine and three or ten and two. Either hand steers, with model-specific wheel travel when available and immediate reversal from full lock.
- In cars with tracked steering, hold R1 and squeeze R2 just outside the wheel grab zone to equip. Release both, then pull R2 to fire. Repeat the chord to holster. A trigger held when leaving the car must be released before it can fire on foot.
- Bike Weapon Grip and Car Weapon Grip independently select an equip/holster chord or hold-to-aim. Bike drive-by aiming retains the rider fit and gives GTA control of the weapon wrist and fingers. Bicycle Auto Fit saves spine and neck adjustments per model and rider. Auto Fit limits extra forward tuck on bicycles and motorcycles.
- Cars and motorcycles send engine feedback to gripping hands. With a radio station selected, engine RPM and throttle supply the vibration so radio bass stays out of the controllers.
- In cars and on bikes, hold right grip by the right ear to use the native weapon wheel, including while the drive-by weapon is equipped.
- Armed drivers can aim along the weapon sights and use the left stick for acceleration or bicycle pedaling. Car grips keep their contact as the entry animation settles.
- On Quest 3 and Sense, full forward left-stick travel sprints on foot. Partial travel keeps analog movement and right A/Cross jumps or vaults in gameplay and confirms in menus with the default bindings.
- Quest 3 gains left-thumbrest D-pad shifting and a short left Menu tap for Trainer. Quest and Sense use a right-stick down flick for on-foot crouch.
- Sense weapon recoil follows the firing hand and confirmed support grip. Test pictures include the vehicle and weapon. DLSS Super Resolution follows the selected quality level.
- The Windows switcher recognizes both previous public port launchers and can upgrade them directly or restore upstream first. [Release notes and controls](docs/releases/PSVR2.3.md)

## 1.0.5-psvr2.1

- Toggle each hand onto its handlebar, steer with both hands and adjust steering sensitivity in Trainer. Engine haptics follow stereo audio for each latched hand.
- Fit the rider to the cockpit view with per-model adjustments. Bagger and Avarus have individual grip corrections. Trainer can take a stereo test picture on a ten-second delay.
- Switch the existing 1.0.5 launcher between upstream and the port. The port stages its rider automatically on Play. [Switcher and controls](docs/PSVR2.md)

## 1.0.5

1.0.4 was a test candidate and was not published. Its changes are listed here with the 1.0.5 fixes.

### Added

- **Stereo Theatre** presents supported in-engine Story cutscenes on a fixed screen in stereo. **Stereo Theatre** is the default. A saved choice is preserved and can be changed under **VR Menu → Settings → Camera → Cutscenes**. [Cutscene camera guide](docs/VR_MENU.md#watch-cutscenes-in-stereo-theatre)
- **Quick recenter** outside SteamVR. Center both sticks, click **L3 + R3** and release both. SteamVR uses the same gesture for the VR menu and retains its configurable keyboard shortcut. [Runtime shortcuts](docs/VR_CONTROLS.md#open-the-vr-menu-and-recenter)
- Each free tracked hand uses the game's closed-fist pose when you squeeze its trigger while unarmed. The physical strike and guard controls keep their existing behavior. [Physical interaction](docs/VR_CONTROLS.md#physical-interaction)

### Fixed

- Fixed a crash when adjacent interiors reused the same entrance or exit portal and one of them unloaded.
- The Suite handles **Access is denied** when Windows still lists an exited GTA process. A live process still blocks launch and maintenance.
- Preserved stick-click timing when routing single clicks, double clicks and two-stick gestures. With the default controls, double-click **R3** from the driver's seat to switch between cockpit and third person. Click once and release to take out the phone. [Driving camera and phone bindings](docs/VR_CONTROLS.md#vr-action-bindings)
- Stereo Theatre falls back to the regular VR camera if its stereo frame cannot be presented. A failed pair is discarded together, and stale depth references are released.
- Added per-eye SR/NR diagnostics around presentation changes to help identify active rendering paths and fallbacks. [Graphics troubleshooting](docs/TROUBLESHOOTING.md#mods-and-graphics)
- If the first stick is still held when you press the second after the 0.1-second window, the second click is ignored until you release it. It no longer forms the **L3 + R3** gesture or the virtual D-pad, and it does not reach the game. The first click keeps its own action. [Runtime shortcuts](docs/VR_CONTROLS.md#open-the-vr-menu-and-recenter)
- **Check files** now also checks the runtime files the game loads from the Suite library, restores them, and reports success only when every file is correct. The Suite can rebuild a missing runtime record and damaged stored copies from this launcher's verified package. It reports files that need further attention. Files held by another program are named for a retry. [Repair and recover](docs/INSTALLATION.md#repair-and-recover)
- **Update GTAVXR** finishes an earlier update to another version that stopped half way, instead of refusing it, including the old files that update still had to remove. A stored file of an old version that no longer matches its record is kept in **reports\damaged-store** and reported, not deleted. [Update and keep your data](docs/INSTALLATION.md#update-and-keep-your-data)
- The Suite shows OFXR as generating frames only when OFXR's status belongs to the running game. When the status does not say whether OFXR is generating, the Suite says so instead of reporting no generation. The status is also shown on the Play screen while the game runs. Values OFXR has not measured show as **not measured**. **Create recommended profile** changes one setting in one OFXR profile. **Undo OFXR change** restores only that setting and keeps other edits, the encoding, and line endings. [OFXR Bridge](docs/GRAPHICS.md#ofxr-bridge)
- **Remove GTAVXR completely** lists libraries and launchers separately and says which DLSS models are removed and which are kept. [Remove GTAVXR completely](docs/INSTALLATION.md#remove-gtavxr-completely)
- Extended Suite validation for in-place updates from 1.0.0, 1.0.2 and the 1.0.4 candidates, and for portable launcher replacement. [Update and keep your data](docs/INSTALLATION.md#update-and-keep-your-data)

## 1.0.3 — development changes included in 1.0.5

- Corrected a Windows executable header issue in the game image that could prevent the OFXR layer from loading.
- Kept existing HUD images when the runtime refuses to grow a panel. A panel can retry or be omitted temporarily without dropping the game projection. Session or device failures still follow the normal recovery path.
- The Suite can offer **Update GTAVXR** when a newer package replaces an earlier candidate with the same version number. It recognizes eligible earlier launchers by their exact identity.

- Update names an occupied file and tells you when to retry. Check files distinguishes a blocked repair from files without a verified replacement.
- Choosing the recommended OFXR profile again makes Undo available after an editor changes the spelling of the off value.
- A crash can leave a size-limited local minidump and its exception signature in the session logs.

## 1.0.2

- Added SteamVR support through OpenXR. Quest 3 via Steam Link verified in Story Mode. Fixed world presentation and duplicate SteamVR startup waits.
- Restored subtitles and objective text in VR and added movable subtitles with a placement guide. HUD changes keep notifications and wanted stars visible in more cases.
- Select the exact Story save before launching a profile. Start a new story or import saves into the existing profile.
- Migrate 1.0.0 profiles in place, choose where the Suite stores its data, and remove GTAVXR completely from managed locations.
- Expanded remapping for special ability, cover, stealth, phone, vehicle camera, aircraft fire and aircraft weapon selection. Added a choice of grip or trigger for weapon support and reload interaction with the free hand.
- Improved graphics and content compatibility checks, disk-space messages, and interrupted-session recovery.

## 1.0

First public release of GTAVXR by LVL.

- Install, configure, and launch GTAVXR from the Suite.
- Explore the open world and play Story Mode missions in VR with OpenXR, head tracking, and motion controllers.
- Manage saves by profile, copy your GTA V Legacy progress, or start a new story.
- Use the integrated Trainer and Script Host for compatible mods.
- Import content packs and choose graphics options by profile.
- Browse code and tests for individual components.

[Compatibility](docs/COMPATIBILITY.md) · [Known issues](docs/KNOWN_ISSUES.md)
