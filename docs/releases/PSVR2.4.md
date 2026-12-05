# GTAVXR 1.0.5 PSVR2.4

A driving and controls update for GTA V Legacy Story Mode. It supports PSVR2 Sense through SteamVR and Quest 3 Touch controllers. Install it over official GTAVXR 1.0.5 using the included Windows switcher.

**Fixed in PSVR2.4:** Sense drivers can grab at nine and three or ten and two, and steer back from full lock with the first return movement. The previous release estimated contact from the controller origin on Sense, which could place hands high on the rim and give incorrect steering as the driver turned back.

Upstream 1.0.5 already provides tracked steering, hold-to-grip wheels and handlebars, road feedback, drive-by aiming and optional left-stick throttle. This fork adds the following changes. [Upstream controls](https://github.com/LVL-VR/GTAVXR/blob/v1.0.5/docs/VR_CONTROLS.md)

| Change | How it works |
| --- | --- |
| Car steering and grips | Squeeze near the rim with either hand. Reach for nine and three or ten and two to choose your grip. A held hand follows the wheel as the entry animation settles. On Sense and Quest, pickup uses the rendered free palm’s distance to the steering-wheel rim. Neutral grabs stay on the corresponding side, and two-hand steering follows the rotation between the controllers. Steering uses the model’s wheel travel when available and responds when you turn back from full lock. |
| Motorcycle steering and grips | Toggle each hand onto its handlebar. Two attached hands steer from a calibrated neutral position. Adjust sensitivity in Trainer. |
| Motorcycle and bicycle rider fit | Auto Fit keeps your cockpit viewpoint and fits the rider to it. Park in cockpit view, sit normally and attach both grips so the fit can be checked and saved for remounting. Bicycle fit is saved by model and rider. The fit limits extra forward tuck while pedaling or riding. |
| Armed driving | With tracked steering enabled, reach just outside the right grip zone. Hold right grip and squeeze the right trigger to equip. Release both, then pull the trigger to fire along the weapon sights. Repeat the chord to holster. To switch weapons, hold right grip by your right ear, tilt the right stick and release grip to confirm. With **Stick throttle while aiming** enabled, push the left stick forward to accelerate or pedal and pull back to brake. |
| Engine and weapon feedback | Car and motorcycle engine vibration goes to each hand gripping the wheel or bar. With the radio off, the controllers receive stereo bass. With a station selected, engine RPM and throttle drive the feedback. On Sense controllers, confirmed shots pulse the firing hand, and a confirmed support grip also receives recoil. The haptics strength setting scales the pulses. |
| On-foot movement | Use partial left-stick travel for normal analog movement and push past 90% forward to sprint. Ease back to 85% to stop sprinting. Press right A on Quest or right Cross (×) on Sense to jump or vault while running. The same right button confirms in menus. Left X/Square also jumps with the default layout. An explicit right-button remap in the on-foot layout takes priority. |
| Quest 3 and crouch controls | On Quest 3, touch the left thumbrest and move the right stick for D-pad input. A quick tap of the left Menu button opens Trainer when the runtime delivers the button. On Quest and Sense, flick the right stick down on foot for crouch/stealth. Trainer suppresses the gesture while open. |
| Graphics and diagnostics | DLSS Super Resolution uses the quality level selected in the launcher. CheekyFoveatedDLSS is optional. If head movement makes the world appear wavy with Cheeky active, turn Cheeky off to check the native DLSS image. **Trainer → Settings → Take Test Picture (10s)** saves both eye images with the vehicle and weapon context. |

**Driving settings** are under **Trainer → Settings → Bike & Vehicle Settings**. Choose **Toggle R1 + R2** or **Hold R1** independently for **Car Weapon Grip** and **Bike Weapon Grip**. In hold mode, squeeze the right grip away from the wheel or handlebar to equip and release to holster. Wheel and handlebar grip toggling has its own setting. On Quest, R1 is right grip and R2 is the right index trigger.

## Install, upgrade or restore

1. Close GTA and the Suite. Extract the ZIP so **Switch-GTAVXR.bat** is beside the **GTAVXR.exe** your existing shortcut opens. The switcher accepts official 1.0.5 and the published PSVR2.1, PSVR2.2 and PSVR2.3 launchers.
2. Run **Switch-GTAVXR.bat**, check the displayed launcher path, and choose **1. Use PSVR2 port**.
3. Start your usual VR runtime, open the same shortcut, select your existing profile and press **Play**. The launcher stages the matching bridge, trainer and rider automatically.
4. To restore official 1.0.5, close GTA and the Suite and select **2. Restore upstream 1.0.5** in the same switcher. Keep **GTAVXR.upstream-1.0.5.exe.bak** beside the launcher. If the backup is missing, the switcher can recover a verified copy from the official release. For offline recovery, supply a stock copy with `-UpstreamSource`. [Official GTAVXR 1.0.5](https://github.com/LVL-VR/GTAVXR/releases/tag/v1.0.5)

Both modes use your existing profile, saves and graphics settings. If you installed experimental scripts or DLLs by hand, restore those separately for an upstream comparison.
