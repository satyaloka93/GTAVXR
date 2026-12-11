# Update log

## 2026-12-11

* Removed the REGEN trainer menu entries while retaining CAS and the separate backend. Updated the embedded trainer validation hash; packaging preserves the installed launcher code and other payloads. Evidence: OFXR-Bridge/build/trainer-no-regen.

## 2026-12-10

* Recorded [compact gun fits across both draw palettes](porting/diagnosing-a-vr-port.md) and the [Stryder's grip and ride layout](porting/vehicle-grips-and-steering.md).

* Recorded the [Cheeky REGEN runtime controls and D3D11/D3D12 shared-eye probe](porting/diagnosing-a-vr-port.md#estimate-the-budget-for-a-foveated-rgb-model).

* Recorded the [trained REGEN stereo replay and wider-context crop comparison](porting/diagnosing-a-vr-port.md#estimate-the-budget-for-a-foveated-rgb-model).

* Recorded the [REGEN stereo crop inference measurements](porting/diagnosing-a-vr-port.md#estimate-the-budget-for-a-foveated-rgb-model).

* Recorded the [scoped SteamVR executable and runtime audit](porting/diagnosing-a-vr-port.md#verify-what-the-executable-patch-supplies).

* Recorded the [GTAVXR executable patch and build provenance audit](porting/diagnosing-a-vr-port.md#verify-what-the-executable-patch-supplies).

* Recorded [bat and nightstick cue routing and the Stun Rod wrist fit](porting/diagnosing-a-vr-port.md#verify-physical-melee-audio).

* Recorded the [live 20-entry melee audio audit and swing threshold](porting/diagnosing-a-vr-port.md).

* Recorded the armed melee cue and haptics routing in the [combat replay guide](porting/diagnosing-a-vr-port.md).

* Recorded [switcher recovery from a cached game-executable path](porting/diagnosing-a-vr-port.md).

## 2026-12-09

* Added the armed-player replay for [Cross/A jump, crouch and menus](porting/vehicle-grips-and-steering.md).

* Recorded [headset corroboration of controller-position turns](porting/diagnosing-a-vr-port.md#separate-head-turns-from-walking-direction).

* Recorded the [walking gaze regression and sustained-glance replay](porting/diagnosing-a-vr-port.md#looking-down-and-recovering-forward-travel).

* Recorded the [motorcycle arm twist follow-up](porting/seated-body-ik.md#motorcycle-arm-twist-with-a-solid-grasp).

* Documented [forward realignment and bounded on-foot pose corrections](porting/diagnosing-a-vr-port.md#looking-down-and-recovering-forward-travel).

* Documented the [driver brake and right-hand aim regression replay](porting/vehicle-grips-and-steering.md#brake-input-and-right-hand-aim).

## 2026-12-08

* Added the [pre-shot trigger pull and progressive L2 braking](porting/vehicle-grips-and-steering.md#optional-sense-haptics) handoff.

* Recorded the [optional Sense adapter and OpenXR handoff](porting/vehicle-grips-and-steering.md#optional-sense-haptics).

* Added the standing-turn regression and the difference between controller positions and wrist orientations to the [on-foot heading check](porting/diagnosing-a-vr-port.md#separate-head-turns-from-walking-direction).

* Recorded the [bedroom head, hip and walking replay](porting/diagnosing-a-vr-port.md#separate-head-turns-from-walking-direction).

* Recorded [DriveV handling verification and its relationship to the seated VR stabiliser](porting/vehicle-grips-and-steering.md#distinguish-handling-changes-from-headset-motion).

## 2026-12-07

* Traced the [SteamVR resolution override, DLSS input and output sizes, and CAS GPU cost](porting/diagnosing-a-vr-port.md#trace-resolution-from-the-runtime-to-the-headset).

* Added the [original and tweaked MVGA parked Issi comparison with OFXR off](porting/diagnosing-a-vr-port.md#verify-the-normal-launch).

* Added the [CAS navigation regression and OFXR performance comparison](porting/diagnosing-a-vr-port.md#verify-the-normal-launch).

* Recorded the [native MVGA file length rejection and in-game mount test](porting/diagnosing-a-vr-port.md#verify-the-normal-launch).

* Recorded the [compact weapon mesh sections and missed melee damage cases](porting/diagnosing-a-vr-port.md).

* Recorded the [trigger versus grip comparison](porting/diagnosing-a-vr-port.md) and the two native flashlight transitions under sustained aim.

* Recorded the [non-aimed shotgun light readback and physical impact comparison](porting/diagnosing-a-vr-port.md), including the missing Circle reference hit.

* Recorded [standing pedestrian contact distances and the bump logger’s blind spot](porting/diagnosing-a-vr-port.md) for reports of being unable to approach an NPC.

* Recorded the [Pistol and Tactical SMG support poses](porting/diagnosing-a-vr-port.md), their measured solver targets and the limit of the autoplay comparison.

* Added the [delayed melee contact and shifted shotgun flashlight cases](porting/diagnosing-a-vr-port.md).

* Recorded the [continuous melee movement, 100% impact and slow scoped sweep replays](porting/diagnosing-a-vr-port.md).

* Added the [scope stabilization and grip-to-aim replay](porting/diagnosing-a-vr-port.md).

* Traced the [original cloth swing and nine fist impact samples](porting/diagnosing-a-vr-port.md) following the headset report of a distorted minigame cue.

* Recorded the [physical melee mixer test](porting/diagnosing-a-vr-port.md), including a silent swing record and an impact lost in street ambience.

* Recorded the missing L3-only D-pad gesture and its [timed controller replay](porting/diagnosing-a-vr-port.md).

* Added the separate hold and highlight inputs used by the [story character selector](porting/diagnosing-a-vr-port.md).

* Recorded the reversed lateral pull and the independent body and fixed-prop measurements in the [VR port diagnosis guide](porting/diagnosing-a-vr-port.md).

* Recorded the standing pedestrian contact failure, the final rendered fingertip measurement and the independent object pickup control in the [VR port diagnosis guide](porting/diagnosing-a-vr-port.md).

## 2026-12-06

* Recorded headset verification of [bicycle pedaling with the phone open](porting/vehicle-grips-and-steering.md) on PSVR2 and Quest 3 for PSVR2.5.

* Recorded the [bicycle phone pedal failure and scoped correction](porting/vehicle-grips-and-steering.md), the confirmed bicycle handset and the rider’s MVGA speedometer finding.

* Verified the [stock motorcycle handset](porting/vehicle-grips-and-steering.md) in both eyes against the Sultan with manual PSVR2 phone input.

* Recorded the [stock handset creation and stow test](porting/vehicle-grips-and-steering.md), including the remaining stereo visibility and dismount failures.

* Traced the [bike handset pause](porting/vehicle-grips-and-steering.md) to the motorcycle and bicycle animation-reset flag and recorded the direct-call crash.

* Added the paired Sultan and Bati captures and the failed inventory experiment to the [vehicle phone diagnosis](porting/vehicle-grips-and-steering.md).

* Recorded the failed Scaleform experiment on three motorcycles and traced the [native car handset task](porting/vehicle-grips-and-steering.md).

* Recorded the [missing motorcycle handset](porting/vehicle-grips-and-steering.md) after a successful wrist handoff and the checks for a live world-space phone draw.

* Added the [bike phone wrist and input handoff](porting/vehicle-grips-and-steering.md), including incoming calls and the post-call dismount check.

* Added the [phone and throttle input case](porting/vehicle-grips-and-steering.md) and its headset checks.

## 2026-12-05

* Recorded the follow-up headset result for the PSVR2.4 wheel correction.

* Added the [Sense wheel-contact and full-lock replay](porting/vehicle-grips-and-steering.md) and the receipts used to check the correction in a headset.

* Published the [VR porting field guide](porting/index.md) and its seated-body and vehicle-interaction case studies.
