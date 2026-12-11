---
type: case-study
title: Fitting a seated body to a fixed viewpoint
description: How a misleading missing-joint message, an overwritten skeleton pose and vehicle-specific seat geometry produced similar headset symptoms.
tags: [vr, porting, inverse-kinematics, animation, calibration]
timestamp: '2026-12-05'
---

# Fitting a seated body to a fixed viewpoint

The rider wanted to keep their eye position and reach, fit the body underneath them, and preserve the game’s grasp on each bar. Moving the camera could hide the collar on one motorcycle while putting the next bike’s grips out of reach. Treat the eye pose, left grip and right grip as three independent observations. Measure all three when trying a fit.

## When the game says the shoulders are missing

The old trainer combined several failures into one “joints unavailable” message. In a parked Bati capture, the left upper arm resolved to bone 53. Native position queries returned sensible coordinates. The fit’s conversion of those coordinates produced NaNs. The actor matrix contained NaN in its fourth column, and using all 16 raw lanes in a general inverse contaminated otherwise finite XYZ values. Reconstructing the documented affine column from the three spatial axes and origin put the shoulder within 0.02 mm of the independent game query on that sample.

For a new engine, log the lookup result, skeleton identity, raw XYZ, parent transform, converted XYZ and a second position obtained through the game API **on the same tick**. Establish matrix layout, handedness, units, and point versus direction transforms. A wheel axis takes rotation only; a wheel center also takes translation. Recover padding only when the format is known. Reject unusable spatial data and identify the specific joint and stage in the calibration result. [Affine conversion and fit](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/Psvr2Crouch.cs) · [Managed replay](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/tests/BikeBodyReplay.cs)

## Prove that the drawn mesh moved

After fixing the conversion, a script-side readback put the shoulders 16.5 cm and 7.1 cm lower. The game’s independent shoulder readings changed by only about 0.6 mm and 2.1 mm. The jacket still crossed the gauges in stereo. This narrowed the investigation to pose timing and which skeleton fed the draw.

Trace the mounted animation through local pose assembly, global bone matrices and the skinning palette consumed for the player draw. Mark one bounded shoulder change, hold the camera fixed, and compare the pre-write value, post-animation value and both eye images. In GTAVXR the adapter runs after the original mounted pose pass. On the next pass it restores a prior edit only if the actor, skeleton, palette and written value still match. This prevents accumulated corrections and avoids overwriting a newer animation after a remount. Another engine may expose a supported post-animation IK layer for the same job. [Mounted pose application and restoration](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/native/bike_pose_105.cpp)

In a later parked Bati comparison, the eye midpoint moved 0.7 cm and clearance above the higher shoulder increased from 2.1 to 17.4 cm. The collar cleared the gauges in both eyes. The wrist-to-knuckle midpoint remained about 6 cm from each marker in both phases. That comparison verified a torso correction; finger placement needed its own close stereo view.

## When only the right hand disappears

On two bikes the right palm measured roughly 36 cm left, 30 cm back and 35 cm above its bar, yet the native hand solver reported a millimetre-scale residual. It had accurately reached the wrong target. The managed library stored each XYZ vector in 16 bytes. The native reader advanced 12 bytes to find the second vector, so its right target consisted of left padding, right X and right Y. Left-hand tests and native-only fixtures both passed.

Use distinct, asymmetric coordinates for both hands and read back the values at the receiver across the actual language boundary. Repeat with only the left hand, only the right, both hands, turned bars and a rotated rider frame. This port passed six scalar coordinates explicitly. Only after those agreed did stereo images justify small corrections for individual bike models. Keep one correctly aligned bike in that test so a model-specific trim cannot silently shift every grasp. [Managed-to-native hand replay](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/tests/HandInteropReplay.cs)

## Fit the particular rider and vehicle

1. **Capture a settled reference.** Park, choose the intended cockpit viewpoint, and sample the eye midpoint, seat landmarks, neck, shoulders, elbows, wrists and both bar markers in vehicle-local space. Wait for the entry animation and hand state to settle. Save the result only after verification. On a remount, qualify it against the rider and vehicle model; preserve later room-scale head movement.
2. **Solve for a reachable body.** Try the authored pose first. Measure seat travel and each arm’s segment lengths before moving the torso. The Carbon RS and BF400 supplied about 43 and 41 cm of fore/aft seat separation. An earlier 28 cm cap excluded feasible fits. In replay, using measured seat travel and both arm constraints recovered all eight first-clip samples and 20 of 22 alternatives. Two alternatives still failed. On models with coincident seat markers, evaluate a supported articulated torso pose and its neck clearance.
3. **Give each limb an owner.** A latched bar owns its grasp; a free wrist follows tracking; the game can own an aiming wrist and its finger curl. Connect the fitted shoulder and elbow to that wrist. Keep the torso fit through drawing and holstering. On a bicycle, include a pedaling cycle so the lower-body animation remains intact while checking forward tuck.
4. **Retest the counterexample.** Compare an upright bike, a low sport bike, the failing model and one previously good model. On each, inspect both eyes with both hands free, left only, right only, both held and one released. Refit, dismount and return. A saved arm-reach record and a saved body-pose anchor represent different results; report which was actually applied.

[Recorded rejected seat geometries](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/tests/ride-seat-geometry.tsv) · [Coincident-seat fixtures](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/tests/ride-single-seat.tsv) · [Fit persistence](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/code/shared/bike_rider_fit.h) · [Native pose replay](https://github.com/satyaloka93/GTAVXR/blob/v1.0.5-psvr2.3/tools/psvr2-crouch/tests/mounted_pose_test.cpp)

### Motorcycle arm twist with a solid grasp

The December 9 ride log recorded palm contact on the Akuma, Sanchez 2 and Sanchez. Palm clearance alone could not identify which arm looked twisted. The held-arm solver now carries the native elbow bend through the change in reach. For a bend facing sharply away from the bike's down/back plane, it biases the elbow toward that plane. Log each held side's final elbow bend and outward offset with the bike model on grip transitions. Check both arms in stereo before validating an individual model.
