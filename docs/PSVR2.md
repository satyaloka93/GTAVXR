# PlayStation VR2 through SteamVR

GTAVXR runs on PSVR2 with the PC adapter through **SteamVR's OpenXR runtime**. In the Suite, choose **SteamVR** as the OpenXR runtime (or leave it on **Automatic** with SteamVR set as the active Windows runtime).

## Switch between upstream 1.0.5 and the PSVR2 port

1. Install official GTAVXR **1.0.5** for GTA V Legacy. Close GTA and the Suite.
2. Extract the fork's release ZIP beside the `GTAVXR.exe` you normally open. Double-click **Switch-GTAVXR.bat** and choose **1. Use PSVR2 port**. The switcher shows the exact launcher path and active build before you choose. [Download the PSVR2 switcher](https://github.com/satyaloka93/GTAVXR/releases/tag/v1.0.5-psvr2.2)
3. Start SteamVR and open your usual GTAVXR shortcut. Use your existing Suite profile and select **Play**. The matching rider loads automatically.
4. To go back, close GTA and the Suite, run the same switcher and choose **2. Restore upstream 1.0.5**. Keep the verified `GTAVXR.upstream-1.0.5.exe.bak` beside your launcher.

The switcher updates one launcher. The port stages its bridge and trainer in a separate runtime folder in the Suite library. It stages the rider for the session and creates zero profile mod entries. Both modes share your ordinary profile, story saves and graphics preferences. If you installed an earlier development bridge or rider manually, restore your original 1.0.5 runtime and disable that rider for a stock comparison.

You can select upstream first from the supported development launcher or a PSVR2 launcher without its backup. The switcher keeps the development EXE separately. To reconstruct the upstream backup it uses a verified local copy or downloads official 1.0.5 from LVL-VR. For offline use, supply `-UpstreamSource "D:\VR\upstream\GTAVXR.exe"`.

For a custom location, pass the launcher explicitly, for example `Switch-GTAVXR.bat -Mode Port -Launcher "D:\VR\GTAVXR.exe"`. The other modes are `Upstream` and `Status`. When run without a path, the switcher looks beside the script, then at the last file-picker selection, then in the standard installed launcher folder, then opens a file picker.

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
| Move / turn | Left stick / right stick |
| **D-pad** | **Touch Triangle (don't click) + push the right stick** (Up = phone in GTA). Turning is blocked while you touch Triangle. |
| Context action (primary / secondary) | Hold **L3** + **Cross** / **Circle** |
| Stealth | Tap **L3** |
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
| Driving | Tracked steering: hold **L1/R1** on the wheel. **R2** accelerates, **L2** brakes. |
| Aim from the driver's seat | Hold **R1**, fire with **R2** |
| Radio wheel in vehicle | Left shoulder, hold **L1**, tilt the left stick |
| Aircraft | **Cross** fires, **Square** cycles weapons, grip the cockpit controls |
| Parachute | **Cross** (Normal), or grip the ripcord (Immersive) |
| VR on / off | **F10** |

Square, Triangle, Cross, Circle, L3 and R3 can be remapped per context under **VR Menu → Settings → Controller buttons**, and gestures under **VR action bindings**.

## Bike grips and rider fit

Use cockpit view. The bundled rider reads the left and right grip bones on the current bike. Engine vibration follows the stereo audio separately for each controller while that hand is latched.

Bring each controller near its side of the handlebar and tap its grip button (L1 or R1). Bring the controller within 15 cm of the corresponding grip marker. GTA’s riding animation takes over that hand when it latches. The free hand follows your controller within reach of its animated shoulder. The companion measures the rider’s arm length from a bent elbow. Tap that button again to free the hand. With both hands attached, hold your normal riding position for a quarter second to establish straight ahead. Bringing the right hand back relative to the left steers right. At the default sensitivity, for maximum steering move each hand about 5 cm in opposite directions. Moving both hands together lets you shift your body while riding straight. With one hand attached you can steer with the stick.

Open **VR Menu → Trainer → Settings → Bike & Vehicle Settings** for riding controls. **Take Test Picture (10s)** is on the main Settings page. Close Trainer and look at the problem. Both eye images save in the current Suite session’s `native/activation-*` folder.

| Setting | Effect |
| --- | --- |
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
