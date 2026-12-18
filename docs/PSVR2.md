# PlayStation VR2 through SteamVR

Trainer → Settings → **High-Zoom Scope Stabilization** adds damping to small hand movements through the magnified range, including partial zoom. Adjust it live in 10% steps. The default of 0% keeps the original response. Higher values steady the sight and make fine corrections take longer to settle.

GTAVXR runs on PSVR2 with the PC adapter through **SteamVR's OpenXR runtime**. In the Suite, choose **SteamVR** as the OpenXR runtime (or leave it on **Automatic** with SteamVR set as the active Windows runtime).

## Switch between upstream 1.0.5 and the PSVR2 port

1. Close GTA and Suite. [Download PSVR2.12](https://github.com/satyaloka93/GTAVXR/releases/tag/v1.0.5-psvr2.12) and run **GTAVXR-PSVR2.12-Setup.exe**. Choose **1** to install or upgrade or **4** to choose an existing launcher. The full ZIP also includes the BAT switcher and optional graphics installers.
2. Open the verified launcher and use your existing profile. [Setup, VisualV, MVGA and troubleshooting](releases/PSVR2.12.md)
3. To switch back, disable fork-specific profile mods, close GTA and Suite, then choose **2** in setup. Keep the verified upstream backup beside the launcher.

The switcher updates one launcher. The port stages its bridge and trainer in a separate runtime folder in the Suite library. It stages the rider for the session and creates zero profile mod entries. Both modes share your ordinary profile, story saves and graphics preferences. If you installed an earlier development bridge or rider manually, restore your original 1.0.5 runtime and disable that rider for a stock comparison.

The PSVR2.12 switcher can upgrade public PSVR2.1 through PSVR2.11 directly. You can also select upstream first from the supported development launcher or a PSVR2 launcher without its backup. The switcher keeps the development EXE separately. To reconstruct the upstream backup it uses a verified local copy or downloads official 1.0.5 from LVL-VR. For offline use, supply `-UpstreamSource "D:\VR\upstream\GTAVXR.exe"`.

If you see an error for `GTAVXR_SourceBaseline.exe` in the GTA V Legacy folder, close the switcher and open the properties of your usual GTAVXR shortcut. Use its **Target** ending in `GTAVXR.exe`. The standard target is `%LOCALAPPDATA%\Programs\GTAVXR\GTAVXR.exe`. PSVR2.7 may have remembered the mistaken path. Delete `launcher-path.local.txt` beside `Switch-GTAVXR.ps1` to clear that selection, or supply the correct target explicitly.

For a custom location, pass the launcher explicitly, for example `Switch-GTAVXR.bat -Mode Port -Launcher "D:\VR\GTAVXR.exe"`. The other modes are `Upstream` and `Status`. When run without a path, the switcher checks the saved selection, the script folder, the usual installation and the desktop shortcut before prompting.

## Haptics

Start with **VR Settings → Haptics → 100%**. Vehicle Rumble controls engine, road, landings and adaptive braking. Weather Haptics controls thunder and rain. Turn off only PSVR2 Rain Taps to keep thunder. The optional Sense bridge adds rain and adaptive triggers. SteamVR users with PSVR2 Toolkit can start `optional/GTAVXR-Sense-Bridge.exe` before or during play. Quest and PSVR2 without a live bridge use OpenXR. OpenXR receives the same requested driving strength. Actual feel varies by hardware.

**Optional CheekyFoveatedDLSS (eye-tracked foveated DLSS):**

1. Put the Cheeky fork's standalone `CheekyFoveatedDLSSHost.dll`, `CheekyFoveatedDLSSRuntime.dll` and its ini files in `<GTA V folder>\CheekyFoveatedDLSS\`. Add `nvngx_dlssnr.dll` there too for Cheeky NR.
2. Copy the optional `CheekyOpenXRLayer.dll` from the release ZIP’s `optional` folder into that same Cheeky folder.
3. Use GTAVXR's **Performance (SR)** preset and let Cheeky handle NR.
4. For eye tracking, PSVR2Toolkit's eye tracking must be running. Set Cheeky's foveation centre to **OpenXR gaze**.
5. Press F11 for Cheeky's menu, which also appears in the headset.



SteamVR presents the Sense controllers to OpenXR apps as **Oculus Touch**, and your **SteamVR binding for GTAVXR decides which physical control drives each action**. The bridge only reads those actions. It never reads the controllers directly. The table shows the default auto-remap plus the two manual additions.

| GTAVXR action | Sense control | Notes |
| --- | --- | --- |
| `stick` | Left / right stick | |
| `trigger` | L2 / R2 | |
| `grip` | L1 / R1 | |
| `stick_click` | L3 / R3 | |
| `primary` | Square (X) / Cross (A) | |
| `secondary` | Triangle click (Y) / Circle (B) | |
| `menu` | **Create**, assigned manually | Auto-remap drops it. Either hand counts. |
| `dpad_shift` ("D-pad Shift Thumbrest Touch") | **Triangle touch**, assigned manually | Left hand. `secondary_touch` (Triangle touch) works the same way. |
| `hand_pose` / `aim_pose` | Controller grip / aim pose | |
| `native_rumble` | Controller haptics | |

The startup log line `XR_INPUT_BOUND` lists exactly what SteamVR bound to each action.

## All controls on PSVR2 (default GTAVXR bindings)

| Action | Sense |
| --- | --- |
| **VR menu** open/close | **Create** (tap), or **Triangle touch + R3**, or **L3 + R3** with the sticks centred, or **F9** |
| GTA pause menu (map, settings) | VR menu → **Game Menu** |
| Recenter | VR menu → **Recenter** |
| Menu navigation | Stick to move, **Cross** to select, **Circle** to go back |
| Mission Completed | Press **right Cross** to continue or **left Square** to expand the results. On Quest, use **right A** and **left X** respectively. |
| Move / turn | Left stick / right stick. On foot, push the left stick fully forward to sprint. Ease back for normal analog movement. |
| Jump / vault on foot | Press **Cross** on the right controller. In menus, right **Cross** confirms. Left **Square** also jumps with the default layout. |
| **D-pad** | **Touch Triangle (don't click) + push the right stick** (Up = phone in GTA). Turning is blocked while you touch Triangle. |
| Context action (primary / secondary) | Hold **L3** + **Cross** / **Circle** |
| Crouch / stealth on foot | Tilt the **right stick down** to toggle. Return it to centre before the next tilt. Opening the trainer suspends this gesture until you close it and centre the stick. |
| Take cover | Hold **L3** about 0.5 s near cover |
| Special ability | Double-click **L3** |
| Phone | Tap **R3**. In the phone: right stick, **Cross** to select, **Circle** to go back. |
| Enter / exit vehicle | **Triangle** |
| Driving camera (cockpit / third person) | Double-click **R3** in the driver's seat |
| Quick reload | **Circle** |
| Weapon wheel | Reach over a shoulder, hold that hand's **L1/R1**, tilt that stick, click it to cycle, release to equip |
| Holster / draw last weapon | Over the shoulder, quick tap of **L1/R1** |
| Fire | **L2 / R2** on the hand holding the weapon |
| Support a weapon | Free hand at the support point, hold its **L2/R2** |
| Revolver / break-action latch | Weapon-hand grip + hold **Cross** (right) / **Square** (left) |
| Cock hammer | Weapon-hand grip, centre the stick, tilt it down |
| Scope zoom | Right stick up / down |
| Grab / throw objects | Hold **L1/R1** near an object; release while moving to throw |
| Punch | Hold **L1/R1 + L2/R2** (fist), then swing |
| Driving in cockpit view | Grip near the wheel with **L1/R1**. In toggle mode, tap again to release. **R2** accelerates and **L2** brakes. |
| Aim from the driver's seat | Car with tracked steering: **R1 + R2** just outside the wheel grab zone to equip, release both, then **R2** to fire. Repeat the chord to holster. Bikes use the same chord off the bar. Choose **Hold R1** independently for either vehicle type in Trainer. |
| Weapon wheel in a vehicle | Reach beside or just behind your right ear, squeeze and hold **R1**, tilt the right stick to select, then release **R1**. |
| Radio wheel in vehicle | Left shoulder, hold **L1**, tilt the left stick |
| Aircraft | **Cross** fires, **Square** cycles weapons, grip the cockpit controls |
| Parachute | **Cross** (Normal), or grip the ripcord (Immersive) |
| VR on / off | **F10** |

Square, Triangle, Cross, Circle, L3 and R3 can be remapped per context under **VR Menu → Settings → Controller buttons**, and gestures under **VR action bindings**.

## Bike grips and rider fit

On foot, move the empty controller to the support point and hold its trigger (or its grip if **Free hand buttons → Grip for support** is selected). For a pistol, bring the hands together before squeezing. Compatible compact SMGs use a point farther forward. A short click confirms support. While supported, shots give the supporting hand a smaller kick. **Settings → Haptics** scales shot amplitude and duration. At 200% the firing controller gets full OpenXR amplitude.

**Bike Weapon Grip** and **Car Weapon Grip** are separate choices in **Trainer → Settings → Bike & Vehicle Settings**. Both default to **Toggle R1 + R2**. On a bike, hold R1 just outside the right bar’s grab zone and squeeze R2 to equip. Release both buttons, then pull R2 again to fire. Repeat the chord to holster. In **Hold R1** mode, start a fresh grip away from the control, keep R1 down to aim and release R1 to holster. A trigger already held for throttle must be released before firing. **Stick throttle while aiming** uses left stick forward for throttle and back for braking or reverse. The same setting works while using the phone or receiving a call. On bicycles, forward pedals and back applies the rear brake. Use the right stick to navigate the phone. The wheel and handlebar grip toggle is a separate setting.

In a car with tracked steering, squeeze near the rim to grab. The left hand at nine o’clock and the right hand at three o’clock have a 19 cm grab distance. The rest of the rim uses 14 cm. Each hand keeps the point on the rim where you squeezed. Reaching near nine and three or ten and two selects those positions. Either hand can steer. Steering uses the car model’s wheel travel when available and responds as soon as you reverse from full lock. In toggle mode the next near squeeze and release lets go. Just outside the grab zone, hold **R1** and squeeze **R2** to equip the selected drive-by weapon. Release both buttons. The weapon stays equipped and a new **R2** pull fires. Repeat **R1 + R2** to holster, including near the wheel. If R2 is already down as the accelerator, release it before squeezing it for the chord. Cars and motorcycles route engine feedback to each gripping hand. With the radio off, each hand gets its side of the game’s stereo bass. With a station selected, engine RPM and throttle drive vibration while the radio plays normally.

With **Auto Fit** on a motorcycle or bicycle, the rider samples the parked spine angle. While riding, it limits additional forward tuck. On bicycles it also measures how far the neck moves toward the bars as the hips advance during a pedal stroke. This uses the parked posture even when the full bicycle fit is deferred. Steering, pedaling and the headset keep their normal movement.

On a bicycle with **Rider Pose** set to **Auto Fit**, sit still in cockpit view and latch both grips. The fork fits the spine and neck to your headset position, then saves the angles for this bicycle model and rider once it verifies the eye position, collar clearance and both grips. The fit returns on remount and follows GTA’s pedaling and standing animations. **Refit This Bike** repeats the measurement.

Use cockpit view. The bundled rider reads the left and right grip bones on the current bike. Engine feedback is active on each latched hand as described above.

Bring each controller near its side of the handlebar and tap its grip button (L1 or R1). Bring the controller within 15 cm of the corresponding grip marker. GTA’s riding animation takes over that hand when it latches. The free hand follows your controller within reach of its animated shoulder. The companion measures the rider’s arm length from a bent elbow. Tap that button again to free the hand. With both hands attached, hold your normal riding position for a quarter second to establish straight ahead. Bringing the right hand back relative to the left steers right. At the default sensitivity, for maximum steering move each hand about 5 cm in opposite directions. Moving both hands together lets you shift your body while riding straight. With one grip attached, hold it steady for a quarter second to establish neutral. Moving the left hand forward or the right hand back steers right. The free hand can aim independently. With a weapon drawn, stick forward supplies throttle. With both grips released, horizontal stick input steers.

## Graphics and performance

Open **VR Menu → Trainer → Settings → Graphics** and select **Sharpening Filter**. CAS is the default. Try Wide for stronger local contrast. If it still looks subtle at 100%, switch to Wide+ and start around 70%. Wide+ also boosts larger details. Lower the setting if bright outlines appear around edges. Use **Sharpness** to adjust any filter in 5% steps. At 0% sharpening is bypassed. The same settings apply to both eyes with or without upscaling. Flat panels and theatre views are excluded.

**Performance Overlay** under **Trainer → Settings → Graphics** saves Off (default), Left or Right and updates live. The panel refreshes once a second during gameplay, including the radial wheel and Trainer. It yields to other layers when the runtime has no space. Flat pause screens and cutscenes hide it.

- **FPS**, **Frame ms** and **P95 ms** use the time between app frame submissions. P95 is the interval that 95% of frames meet or beat. At 90 Hz the refresh budget is 11.11 ms.
- **GPU ms** samples elapsed GPU queue time across both views and HUD preparation. **DLSS+ ms** is the portion for the batched stereo pass including both DLSS evaluations and final output. **HUD ms** measures the queue span after the world copies through layer preparation. These spans can include waits. Unavailable samples show dashes.
- Normal play records **FRAME_PACING** summaries in the active session’s xr.log, even with the panel off. Compare play, wheel and menu frame intervals, sampled GPU spans and overlay draw costs. The over110 counters flag intervals above 110% of the predicted display period. Use SteamVR for compositor reprojection totals.
- The game script reports native wheel visibility separately from the XR radial layer. Check **hud_reports** for live script coverage, **hud_wheel** for GTA’s HUD, and **radial_ui** and **trainer_ui** for the XR paths. Held input alone goes into **held** and overlapping menus into **mixed**. For each category, **gap_ms** covers the time from the previous end-frame return to the next begin callback, **prewait_ms** covers bridge preparation before xrWaitFrame, and **wait_ms** covers the wait itself. These are elapsed times and may include scheduling delays.

**Stereo Batching** is on by default. It combines both DLSS SR evaluations into one GPU submission while keeping independent images and histories. Toggle it live under **Trainer → Settings → Graphics**. Compare the same view with it off if motion looks uneven. Native resolution, menus, cutscenes, neural rendering, REGEN and diagnostic timing retain the regular path. In the session xr.log, each FRAME_TIMING line includes batched_pairs and single_eyes for the last 600 frames. Single eyes can include periodic diagnostic captures.

In the same Graphics page, **DLSS Super Resolution** selects Off, Quality, Balanced, Performance or Ultra Performance for the current profile. **DLSS Preset** requests Auto, J, K, L or M for both eyes. Auto leaves the model selection to DLSS. The runtime or a driver override can affect the result. The letter only applies when SR is on. The separate neural rendering setting is preserved.

An asterisk shows a change since launch. Exit GTA normally through the game and relaunch the same profile. The launcher and Trainer share the SR level. You can leave both settings on their current values if you only want to compare sharpening. A temporary launcher graphics fallback protects the saved choices. The session xr.log records the requested letter and the actual render and output sizes.

Open **VR Menu → Trainer → Settings → Bike & Vehicle Settings** for riding controls. **Take Test Picture (10s)** is on the main Settings page. Close Trainer and look at the problem. The two images show the final world view after any upscaling and sharpening, before separate OpenXR overlays and headset processing. The text file includes output resolution, filter and strength. Both eye images save in the current Suite session’s `native/activation-*` folder. The matching text file records the vehicle model or on-foot state, equipped and selected weapon names and hashes, and any recently confirmed support hand.

### Reporting slow steering or low FPS

1. In a car, on a motorcycle, or on a bicycle, open **VR Menu → Trainer → Settings → Driving Diagnostics (30s)**. Close Trainer and reproduce the issue. You can also start just before getting in.
2. If it helps, reopen Settings and select the same row during the countdown to mark the moment. The timer keeps running. Wait for the save message before exiting.
3. Send the single `driving-*.csv` in the current Suite session’s `native` folder. Mention when the problem started and whether you used a physical wheel. The trace contains no screenshots, audio or world coordinates.

The file identifies the reported headset, OpenXR runtime, controller profiles, selected controller path, vehicle model and driver status. A runtime can emulate a different controller profile. Use the headset and controller path together. A grip mask of 1 means left, 2 right and 3 both. Compare the measured hand angles or handlebar displacement, steering command, pad and observed vehicle steering. Direct car steering can send a zero pad value. Game observations repeat between script updates, so check their age and vehicle ID. Handlebar smoothing can normally produce a temporary difference between target and command.

Each row represents a completed world stereo pair. `frame_ms` measures time since the previous pair. `xr_period_hz` is the rate implied by OpenXR’s predicted frame period. `pairs_per_s` stays zero until the first complete interval. A `slow_pair` spans over 1.5 predicted periods. This measures the app’s submission cadence and cannot account for compositor or wireless streaming loss. The last line reports queue drops and completion. For a local summary, run `python tools/psvr2-release/summarize-driving.py path-to-file.csv` from the source tree.

| Setting | Effect |
| --- | --- |
| Bike Steering Deadzone Compensation | Raise from 0% to help GTA register smaller handlebar movements. Start at 50%, then try 100% if needed. Applies live to one- and two-handed steering on all bikes. The 6 mm neutral band in differential travel and maximum steer stay the same. |
| Bike Steering Sensitivity | Use left/right to choose 50–200%. Higher values require less arm movement. The default is 100%. |
| Rider Pose | Auto Fit keeps the headset view fixed. On a parked motorcycle it checks the animated face, shoulders and reach. If a riding clip needs correction, it fits the hips along the saddle, bends the torso and neck, and solves the arms to the wrists. Both grips must latch before it saves the fixed-view anchor. GTA Animation disables fitting. |
| Bike View Height | Move your eyes up or down from the game's cockpit seat in 1 cm steps. Zero uses the native height. |
| Bike View Forward | Move closer to or farther from the bars in 1 cm steps. Zero uses the native distance. |
| Bike Rider Eye Height | Use the standing floor-to-eye measurement saved in **VR Menu → Calibration → Height**, or set it in centimetres with left/right. Accept returns to the VR measurement. A known height scales free-arm reach. |
| Refit This Bike | Available on a bike in Auto Fit. Close Trainer and sit normally on the parked bike to repeat the measurement. |
| Clear Saved Body Fit | Available in GTA Animation when the mounted bike has a saved riding pose. Clears it for that model. |
| Clear Saved Grip Offset | Appears only on bikes with a saved grab-zone offset from an older build. Clears that offset and restores grabbing at the native bar markers. |

The historical default slider values of −6 cm and +8 cm appear as zero trim. Height and forward adjustments made on a bike are saved for that model. Adjust them on foot to set the defaults for new models. Steering sensitivity applies to all bikes.

## Opening the GTAVXR menu

On SteamVR, GTAVXR ignores the Menu button and opens its VR menu with **L3 + R3** pressed and released with both sticks centred. On PSVR2 the bridge replays these as that chord while you hold them:

- **Create**, after you assign left **Create** to the `menu` action in **SteamVR → Settings → Controllers → Manage Controller Bindings → GTAVXR**. SteamVR's automatic Touch→Sense remap drops Create, so you have to assign it yourself.
- **Triangle touch (without clicking) + R3.** Bare R3 is unchanged.
- **L3 + R3** with the sticks centred, or **F9** on the keyboard.

For the GTA pause menu (map, game settings), open the VR menu and choose **Game Menu**.

## D-pad (Triangle touch + right stick)

Rest a finger on **Triangle** without clicking it, then push the **right stick** in a direction to press D-pad up, down, left or right. Turning is blocked while your finger is on Triangle. Clicking Triangle is still Y.

The bridge exposes this modifier as the **D-pad Shift Thumbrest Touch** action, bound to left `thumbrest/touch`. In **SteamVR → Manage Controller Bindings → GTAVXR**, assign left **Triangle touch** to it. That's the same setup as UEVR's `LEFT_TOUCH` method. The default Triangle touch (`y/touch`) binding also works without editing.

Under the hood, the bridge holds L3 + R3 once the stick passes halfway and keeps them held until you lift your finger. The game's own D-pad chord then picks the direction. Because the stick is already tilted when the clicks appear, it never triggers the centred-sticks menu chord. Map D-pad directions to actions per context in **VR Menu → Settings → Controller buttons**.

## Hand pose

The Touch-emulated Sense grip pose tends to tilt the hands downward. If your hands or weapons look pitched down, use **VR Menu → Settings → hand and weapon calibration**. In another title, about **+26° wrist pitch** corrected it. Use that as a starting point, not a fixed value.

## Diagnostics

The bridge log shows:

```text
XR_SYSTEM name=SteamVR/OpenXR : playstation_vr2 psvr2=1
XR_INPUT_PROFILE left=/interaction_profiles/oculus/touch_controller right=/interaction_profiles/oculus/touch_controller
XR_PSVR2 triangle_touch_r3_menu confirmed
XR_PSVR2 dpad_shift confirmed
```

If the controllers drop out or freeze, check SteamVR's `vrserver.txt` for `[CONT_L/R] Lost` or `The frame is stuck` before you debug bindings. Those point to tracking, battery, lighting or Bluetooth.

## Resolution

At 100% SteamVR scale, PSVR2 recommends about **3400×3468 per eye**. GTAVXR uses the runtime's recommendation, so lower SteamVR's per-app resolution if performance is short.
