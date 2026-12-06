---
type: case-study
title: Grabbing and steering a vehicle
description: Measuring pickup at the visible palm, deriving continuous steering from tracked hands, and handing controls back safely.
tags: [vr, porting, driving, openxr, haptics]
timestamp: '2026-12-06'
---

# Grabbing and steering a vehicle

Three observations answer different questions. The free **rendered palm** tells you what the player can see touching the rim. The **physical controller** tells you how the player moves after grabbing. The **game steering state** tells you whether the vehicle received that movement. Record each independently. Once a hand is pinned, its zero distance to the rim is a consequence of attachment and cannot authorize a new grab.

## A hand could grab only after pulling back

On a Quest 3 drive, the same car accepted a right-hand squeeze at a calculated 3 cm miss, then reported roughly 30 cm misses after re-entry. Another car rejected 17 squeezes at calculated distances of 26–34 cm. The old pickup code projected the wheel bone into tracking space once during entry. Correcting the grip’s clock position after attachment left this earlier decision untouched. Enlarging the capture radius would also admit reaches toward the driver.

On supported car rigs the released fork measures the free hand after GTA builds the mounted pose. It estimates the palm center halfway between the wrist and middle knuckle, then measures it in the same rider-local frame as the wheel. Let **x** and **y** be the palm coordinates across and up the wheel, **d** its signed distance along the shaft, and **R** the rim radius. The shortest distance to a circular rim is:

```text
rim_distance = hypot(hypot(x, y) - R, d)
```

A point in front of the hub can be close to the center and still far from the rim. Preserve the sign of depth in the diagnostic even though distance is unsigned. The GTA implementation models an 18 cm radius, allows a 7 cm pickup tolerance and rejects render samples older than 90 ms or predating a release. It also checks that the controller is tracked. For a different game, measure the mesh, controller-to-palm offset and update latency first. A yoke or a handlebar needs its own handle segments or authored grip markers.

The regression test deliberately makes the two measurements disagree. With the visible palm 1.2 cm from the rim and the old controller estimate 30.9 cm away, a squeeze must attach. With the palm 30 cm in front of **or** behind the rim and the estimate only 1.8 cm away, it must stay free. Repeat with an expired sample, one missing hand and the same vehicle after re-entry. For a latched grab, check the chosen clock and finger curl in stereo as well as the input mask. [Rendered palm measurement](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/native/bike_fingers_105.inl) · [Pickup and handoff replay](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/code/bridge/tests/bike_vehicle_aim_test.cpp)

## Steering and full lock

Use a neutral wheel plane. Measuring controller motion relative to an already animated wheel feeds the output back into the next input. With two grips, project both controllers into the plane and compute the bearing of the vector **right minus left** with `atan2`. A shared translation cancels. With one grip, establish a lever at the grab point. Unwrap angular differences across ±π; rebase the previous sample when changing hands or regaining tracking. Record the initial contact angle separately for each hand so that reaching for 10 and 2 also works.

Distinguish the wheel’s rotational travel from the road wheels’ handling limit and the gamepad filter. The port scales hand rotation using the model’s wheel travel where available. The game side applies the command through one steering path at a time. At full lock, hands can keep turning after the virtual wheel has stopped. An unbounded hidden angle creates a dead interval on reversal. The GTA policy tracks the furthest overtravel and yields on the first returning sample; reaching the physical neutral restores center. Plot a sweep from neutral to both locks, beyond each stop, back by two degrees, then to center. Also move both hands sideways without turning them, release one mid-turn, and re-grab. Look for an unexpected change of sign, a plateau on return or a jump during handoff. [Wheel plane and grip angles](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/code/bridge/car_wheel.h) · [Steering integration](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/code/vr/core/vehicles/steering.h)

## Replaying PSVR2 wheel contact and full lock

A PSVR2.3 drive on December 5 accepted 23 right-hand squeezes at the wheel. Every receipt reported wheel-bone geometry and an empty rendered-palm mask. The release enabled the palm observer, anchored one-hand steering and two-controller rotation only on Quest. Its steering regression test forced the Quest profile even when invoked for Sense.

PSVR2.4 enables those paths on Sense and runs the same fixture for each profile. The fixture places the tracked center 20 cm sideways, captures the visible grasp at nine and three, rotates 120 degrees, then reverses two degrees and returns to neutral. On the released Sense path the first sweep produced normalized commands of +0.084 and +0.094 at the stop and reversal. With paired steering the same sweep produced −1.000 and −0.983, then zero at neutral. Repeat in the opposite direction, with elevated palms at ten and two, and with one controller briefly occluded. These are synthetic inputs. The original drive recorded proximity and contact without a steering time series. In a follow-up PSVR2 headset ride, the driver reported that the correction appeared to resolve the issue. The ride logged rendered-palm grab angles and steering commands.

For a headset check use the same vehicle. Inspect the pickup receipt for the rendered palm mask, its age and distance. The grab receipt records each requested clock in radians. While held, the steering receipt samples controller tracking, paired steering, normalized command and direct-steering ownership once per second. A commanded clock that differs from the visible grasp calls for a draw-time hand check. A changing steering command with a stuck vehicle calls for checking the game-side steering writer. [Diagnostic workflow](diagnosing-a-vr-port.md)

## Sharing buttons and haptics

| Failure | Ownership rule | Transition to replay |
| --- | --- | --- |
| Grip near the wheel draws a weapon; equipping fires immediately | Resolve rim contact first. An off-wheel grip and trigger chord can equip. Consume the chord and require release before a fresh firing pull. | Hold throttle, grip, draw, release, fire deliberately, exit with the trigger held, equip on foot. |
| Opening the phone removes throttle | Read left-stick Y independently of weapon ownership. Confirm the driver’s seat and either the host’s current right-hand phone owner or GTA’s mobile phone task or flag. Apply the same vehicle-specific pedals as armed driving. | Browse with the right stick while varying forward and backward pressure with the left. Stow the phone, change seats and repeat with each controller profile. |
| Phone throttle works but the handset disappears on bikes, and the right hand can stay unavailable after hanging up | On two motorcycles the recorded pedal reached 0.99 or higher. The bike fit could mask the right tracked wrist, and armed driving could supply a continuous virtual squeeze. Give GTA the wrist and fingers while the phone is in hand. Keep stow, exit and left-stick inputs available, then require a fresh squeeze for the next grab. | Start with both bars latched. Receive a call while moving, answer with the stick centered, hang up, re-grip, draw and dismount. Repeat by opening the phone while armed. The offline replay checks the wrist transform and button delivery. Check the handset and actual exit in the headset. |
| Three motorcycles reported a world draw of the live iFruit movie, yet the rider still saw no handset | GTA’s first-person phone script excludes motorcycles and bicycles in its vehicle test. In the 1.0.5 executable, the car driver creates a secondary `CTaskMobilePhone` with mode 2. The bike adapter now requests that same task after yielding the riding clip when the phone opens. It releases the task it requested on stow. | Compare `bike-handset.log` with the headset. It records the game's phone-created and stowing flags, the task's actual running state, and the held object's model, visibility and attachment. Check browsing, answered calls, re-grip and exit. A draw submission or a running task alone cannot verify the headset image. |
| Grip by the ear is swallowed by driving | Route a fresh squeeze at the ear through the native selection gesture. Keep its stick and release available through confirmation. | Open while holstered and while armed, move the hand away, select, then resume steering. |
| A jump binding breaks menu confirmation | Preserve the normal confirm button. Issue jump as an on-foot gameplay action. Re-arm after a held confirm returns to gameplay. | Confirm in the game menu and trainer, close while holding, release, then jump. |
| Engine buzz persists in a free hand; radio bass feels like road vibration | Gate output by the current contact mask for each hand. If stereo audio includes music, use engine telemetry while the radio plays. Trigger weapon pulses from a confirmed shot and the firing/support hand state. | With distinct left and right signals, cycle through neither, left, both, right and neither. Test radio on/off and one- and two-handed firing. |

Exercise these transitions on each supported interaction profile. Log binding paths, physical edges, delivered input and game response. On GTAVXR a script reading left-stick throttle proved the value crossed the bridge; pedal readback and speed were the next checks for whether the car used it. [Input routing](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/code/bridge/session.h) · [Per-hand audio replay](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/code/bridge/tests/bike_audio_test.cpp)

## Run the reference replays

From the PSVR2.3 source root, these PowerShell commands run without a game or headset. Use CMake 3.25 or newer, Visual Studio 2022 C++ and the Windows SDK. Make the OpenXR headers discoverable to CMake for the bridge build; `OPENXR_INCLUDE_DIR` points to the directory containing `openxr/openxr.h`.

```powershell
cmake -S tools/psvr2-crouch/native -B build/pose-replay -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build build/pose-replay --config Release --target mounted_pose_test
ctest --test-dir build/pose-replay -C Release -R mounted_pose --output-on-failure

cmake -S code/bridge -B build/input-replay -G "Visual Studio 17 2022" -A x64
cmake --build build/input-replay --config Release --target bike_vehicle_aim_test bike_audio_test
.\build\input-replay\Release\bike_vehicle_aim_test.exe quest
.\build\input-replay\Release\bike_vehicle_aim_test.exe sense
.\build\input-replay\Release\bike_audio_test.exe
```

The replays check pose geometry, routing and output under controlled inputs. For a new port, finish with a headset comparison on the normal launcher, using the same vehicle, viewpoint, grab, release and re-entry sequence. [Diagnostic workflow](diagnosing-a-vr-port.md)
