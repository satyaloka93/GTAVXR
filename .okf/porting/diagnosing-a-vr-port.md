---
type: guide
title: Diagnosing a VR port
description: A repeatable way to trace a headset symptom through input, simulation, animation and rendering.
tags: [vr, porting, diagnostics, validation]
timestamp: '2026-12-05'
---

# Diagnosing a VR port

Start with one action the player can recognize in the headset. For the GTAVXR driving port, a useful first case was “sit in the same parked car, reach to three o’clock and close the right grip.” That single action crosses tracking, game input, animation, rendering and feedback. Change one stage only after a measurement identifies where the expected result first disappears.

| Player observation | First comparison | Where to look next |
| --- | --- | --- |
| The collar still fills the view after a successful refit | Record both eyes and the drawn neck and shoulders before and after, with the same seat, clip and eye position. | [Seated body IK](seated-body-ik.md) |
| A distant squeeze pulls the hand onto the wheel | At the press, compare free-palm distance and controller distance to the same rim. Record which one authorized pickup. | [Vehicle grips and steering](vehicle-grips-and-steering.md) |
| The visible wheel sticks as the hands return | Plot hand angle, requested steering, delivered steering and visible grasp angle for one full turn and return. | [Steering and full lock](vehicle-grips-and-steering.md#steering-and-full-lock) |
| An isolated test works and ordinary Play fails | Compare the hashes of the bridge, companion and embedded native adapter actually loaded by both sessions. | Verify the normal launch below. |

## Establish what the base game already does

Run stock and modified builds from the same save with the same vehicle, rider, runtime, controller profile and graphics settings. Check both the selected build and the files staged into the game. Try ordinary hold-to-grip, one-hand steering, aiming and road feedback before adding code. Official GTAVXR 1.0.5 already supplied those paths. Discovering that late cost time and obscured which changes improved the experience. A reversible switcher made subsequent comparisons reproducible. [Released controls and upstream baseline](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/docs/releases/PSVR2.3.md)

## Capture one decision across the frame

Give every observation a frame or monotonic timestamp, an actor and vehicle identity, and a stage. A script tick, an XR predicted display time and a draw callback can describe different poses. Keep their original timestamps and compute sample age when joining them. An old pose from the correct model can still belong to the previous mount.

| Stage | Record on the same attempt |
| --- | --- |
| Input | Active runtime/profile, hand, physical grip and trigger values, press/release edges, pose validity and tracking space. |
| Simulation | Actor and vehicle instances and models, seat, equipped weapon, wheel or bar markers, coordinate axes and units. |
| Animation and draw | Pose owner for each wrist, source and corrected joint positions, contacted hand mask, final eye positions and both eye images. |
| Output | Requested action, delivered game control, measured response, active haptic hand and reason for accepting or refusing the action. |

Preserve one known-good model and one failing model as fixtures. Include the first mount, second mount of the same vehicle, one-handed use and release. Save the input that produced the defect before changing a tolerance. A test that starts with a hand already marked “attached” skips the pickup decision entirely. A passing pose-write test establishes that a write succeeded. A parked stereo comparison with a stable eye establishes whether it changed the visible rider.

## Measure the cost at the transition

Capture frame times on foot, across mount, parked, moving downhill and after dismount. Count model lookups, pose publications, native calls, audio updates and image captures separately. Cache model-dependent indices at mount. Keep the current hand input at tracking cadence; put expensive stable geometry queries on a slower clock with a freshness limit. In this port, the rider samples vehicle state about every 40 ms while grip and steering run on XR samples. Full stereo readbacks are requested captures and can add a hitch of their own. These rates depend on the host and headset. [Rider sampling](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/Psvr2Crouch.cs) · [Bridge input and frame timing](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/code/bridge/session.h)

## Verify the normal launch

One Bati comparison showed a corrected rider in an isolated runner. Ordinary Suite Play then staged an older companion from the profile and the collar returned. Rehearse the real launcher’s staging and recovery with an existing profile. Hash the files it materializes, including nested resources. Exercise install, restore, repeat selection and a failed check. Record which result came from a replay and which came from the headset. Another game may have a different loader; the test should still start at the shortcut players actually use. [Session staging test](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-release/Test-PortSession.cs) · [Switcher tests](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-release/Test-Switch.ps1)
