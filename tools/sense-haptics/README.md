# GTA Sense haptics bridge

Start SteamVR with the PSVR2 Toolkit driver and connect the Sense controllers. Open `GTAVXR-Sense-Bridge.exe` and launch GTA through the usual GTAVXR shortcut. The bridge can also join a running game. Its console prints `GTA haptics connected.` when the PSVR2 runtime starts sending data. Close the bridge to return to standard OpenXR haptics. Quest uses OpenXR throughout.

The GTA bridge talks directly to the installed Toolkit C API. Cyberpunk's Enhanced DualSense Support, DSX and its bridge process are separate. To check the driver connection without playing an effect, run `GTAVXR-Sense-Bridge.exe --check`.

- Driving uses the game's gear changes for an R2 shift kick while the right hand holds the wheel or bar. Grabbing the wheel or bars with your left hand arms a continuous L2 resistance curve. The left grip’s road vibration fades as you squeeze the brake. The right grip continues to carry the road. Road and engine feedback follows each gripping hand. A playing radio selects RPM feedback to keep music bass out of the motors.
- A drawn firearm puts a light resistance on the firing trigger before the first shot. Recoil takes priority and the light pull returns between shots. Confirmed automatic shots produce short, separated grip pulses and trigger kicks. Shotguns use a lower, longer pulse. Support-hand recoil requires the game's confirmed two-handed pose. Dry trigger presses produce no shot.
- The game's haptics strength scales the effects. Vehicle Rumble controls driving effects. Menu, focus and stale-game transitions release the adapter's output. Each PCM submission contains 32 signed 8-bit samples at 3000 Hz.

The OpenXR runtime opens the local versioned channel only for a focused PSVR2 gameplay session. A live Toolkit driver, a working PCM clock and a fresh heartbeat enable the advanced route. The game returns to its original output path when the heartbeat expires after 160 ms. The bridge owns road and confirmed shot effects; grip clicks, melee and other native haptics retain their existing routes.

## Build

With CMake, Visual Studio and a PSVR2Toolkit source checkout:

```powershell
cmake -S tools/sense-haptics -B build/sense -A x64 -DPSVR2_TOOLKIT_SOURCE=C:/src/PSVR2Toolkit
cmake --build build/sense --config Release
.\build\sense\Release\sense_adapter_tests.exe
```

## PSVR2.12 settings

Start with **VR Settings → Haptics → 100%**. Vehicle Rumble controls engine, road, landings and adaptive braking. Weather Haptics controls thunder and rain. Turn off only PSVR2 Rain Taps to keep thunder. The optional Sense bridge adds rain and adaptive triggers. SteamVR users with PSVR2 Toolkit can start `optional/GTAVXR-Sense-Bridge.exe` before or during play. Quest and PSVR2 without a live bridge use OpenXR. OpenXR receives the same requested driving strength. Actual feel varies by hardware.
