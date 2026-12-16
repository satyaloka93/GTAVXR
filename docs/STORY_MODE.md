# Story Mode mission tracker

This tracker covers the PSVR2 fork on Sense and Quest Touch. A report on one headset does not establish that both are affected. A mission link identifies the checkpoint. The status comes from player reports and local tests.

**Open** means a player reported a problem. **Retest** means a local change needs confirmation at the actual checkpoint. **Risk** means the mission shares a feature with a reported problem, but nobody has reproduced the issue there. Mark a checkpoint **Fixed** only after the original task advances in VR and regular controls return afterward. Record the build and controller used.

See [where to test next](#where-to-test-next-after-the-jewel-store-and-prologue) for related checkpoints and the evidence behind each priority.

## Checkpoint evidence through 16 December 2026

These are observations from several local builds. No complete campaign run or full regression pass on the final package has been recorded. Session prefixes refer to local UTC logs. Compare `native/story-interactions.log`, `native/foot-controls.log` and the active `xr.log`.

| Checkpoint | Verified in play | Remaining uncertainty |
| --- | --- | --- |
| Marriage Counseling · Bison chase | The player confirmed Franklin’s passenger controls after the Michael switch and subsequent correction. The separate Bison trials below covered repeated use. | The high viewpoint after the winch needs a separate retest. |
| Prologue · Trevor tutorial | PSVR2, `20261215T094037`. The selected actor changed to Trevor 613 ms after release. | This verifies the tutorial switch. The earlier scripted restriction on walking remains. |
| Paparazzo · The Sex Tape | PSVR2, `20261215T083356`. The player confirmed zoom. The bridge submitted the mission picture to XR with a changing field of view, down to 7.5°. | Check control restoration after filming on Quest. |
| Casing the Jewel Store · glasses | The player could frame and take photos. Both PSVR2 (`20261215T233746`) and Quest 3 (`20261216T001154`) recorded both stick directions and submitted fields of view from 20° to 55°. | This measures the view sent to XR. It cannot confirm Lester accepted a particular photo. |
| The Jewel Store Job · Smart route | Quest 3, `20261216T001154`. Franklin attached at 41.69 m, attached again at 47.80 m, and was off the ladder at 50.26 m. Control later returned to Michael in the showroom. | The earlier van entry issue has no separate confirmation. |
| Showroom · partial improvement | Same Quest 3 run. Across 17 corrected samples during cabinet animations, the largest horizontal offset between the displayed view and actor was 3.6 cm. During the scenes the raw offset reached 5.90 m. | Repeated corrections were still needed. A small offset does not establish leg pose, comfort, or whether every B press worked. |
| First load and return to control | The host completed recenter gestures in live sessions. The Quest 3 run recorded a return to normal offsets after the switch to Franklin. | Retest first exterior view and winch handback. A tracking reset cannot resolve a character actually inside collision geometry. |
| Mission Completed · Continue and Expand | The offline replays covered Sense and Quest. Live logs including `20261215T083356` record actions 215 and 216 while the prompts were present. | Verify the screen expands and advances, then check for unintended input when walking resumes. |

## Earlier passenger investigation

The isolated Bison test used one character changing seats. It included 24 hand sweeps and 24 confirmed in-game impacts. GTA kept the same visible object throughout each active interval. An earlier fixed-hand run registered no impacts. Neither run reproduced the mission's character switch. The local controls build includes the passenger change and the results-screen change.

### Marriage Counseling session 20261213T043727

- **Firing.** Both attempts counted down normally to the first empty pistol magazine. Subsequent requests repeatedly showed 12 or 11 remaining. The passenger log then recorded 23 drops from 16 to 15 and 23 returns to 16, with no lower count. The recorded selection was the Micro SMG. The earlier isolated tests missed the sequence of emptying the pistol before changing selection. The candidate uses GTA's normal refill first and permits a single fallback input if the magazine stays empty. The offline replay exercises the input logic, while GTA's response remains unverified.
- **Viewpoint.** Activation 2 showed a 6.33 m change in the sampled headset midpoint at frame 360, followed by a 4.66 m change across a focus interruption by frame 2040. The reference was still 1.72 m away. The available samples around the later winch transition show no comparable jump. The candidate logs camera changes with a sample age so a moving vehicle's earlier position can be distinguished from a persistent vertical offset. It leaves scripted camera placement alone.

### Isolated Bison session 20261213T050952

The test used one actor, a moving Bison and simulated inputs in SteamVR. The probe held the trigger for about 11.3 seconds per selection. The game handled each refill. No partial refills appeared while input remained held. The displayed object stayed visible throughout all 3,048 held samples. The test measured consumption using total counts because the first action after a refill sometimes occurred in the same frame.

| Selection | Consumed | Refills during hold | Median interval between consecutive single decrements |
| --- | ---: | ---: | ---: |
| Pistol | 27 | 2 | 378 ms |
| Micro SMG | 80 | 4 | 100 ms |
| Mini SMG | 60 | 2 | 100 ms |

The target vehicle lost health in every stage. SteamVR recorded 4,852 presents in 53.96 seconds with zero reprojected or dropped frames. The session did not reproduce the character switch, the winch sequence or the original tracking jump.

**Shutdown failure.** After the trial completed, GTA stopped responding to a close request. Its hang detector wrote a dump. The suite recorded `CLOSED` and exit code `-1073741819`. Check the exit code and dump independently of playback and trial completion. All 24 save and replay hashes and the VR settings matched after cleanup.

## Planning boards in stereo

**Confirmed in headset** · The first Jewel Store briefing previously showed photos and notes only in the left eye. On 16 December 2026, the player confirmed the stereo correction on PSVR2 via SteamVR with PSVR2.10. All 20 sampled factory board reports in session `20261216T073624` recorded `depth=1 submitted=1`. Other heists and Quest still need separate confirmation.

The [Jewel controller](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/heist_ctrl_jewel.c#L10136-L10147) draws the artwork as a 3D Scaleform movie. The bridge uses the [board locations and headings](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/standard_global_init.c#L2924-L2937) and the controller's pin coordinates to reproject the board region from the current left image into the right view. The same correction covers the Bureau Raid, Merryweather Heist, Paleto Score and Big Score boards. No failure has been confirmed at those four checkpoints.

The companion checks the active heist scripts every 200 ms. A stale report expires after 750 ms. The bridge checks the camera position, frame and tracking generation before drawing. With the eye processing chain enabled, both depth images must match the frame. With the chain off, only a close, front-facing view qualifies and objects crossing the board can be copied with it. Flat and theatre views are excluded.

The synthetic stereo test checks parallax, foreground masking in each eye and unchanged pixels outside the board on the software renderer and hardware DLSS, with batching on and off. At the briefing, compare a photo corner with its pin one eye at a time, then lean sideways and check the room as you look away. In the session log, `PLANNING_BOARD ... site=factory` identifies the shared Jewel and Bureau site. `depth=1 submitted=1` indicates a depth-tested draw. It cannot verify that the mission artwork reached the headset.

## The Jewel Store Job · Smart approach

The local Arcade experiment was withdrawn. Session `20261214T221852-79cd0401d6f3` logged eight requests and eight timeouts. The overlay drew in both eyes, but it identified a surface along the headset view. That point had no verified connection to the in-game result. The player also reported a failure with gas. The trace cannot confirm which gas item was active.

That earlier build returned input to the standard handler and ignored the old Arcade preference. Offline controller checks cover stick movement and Triangle/Y during and after held input. They cannot establish mission success or confirm that the player can walk or enter the van. Sixteen entry attempts in this session reached the door handler but stopped at the game's busy-state check. The same condition occurred before this experiment.

### Ladder entry on the roof route

In session `20261214T223733-dd9fa4526a67` the player walked into the base and never attached. Eight logged Cross/A requests had `applied=False`. The original log did not record their location or distinguish a blocked input from a rejected request. Those entries alone cannot identify the cause.

The local travel build watches for a sustained forward stick with less than 6 cm of travel over 300 ms. It pauses automatic sprint and body-relative heading while stalled so the normal game controls handle the approach. This can also occur at an ordinary wall. The [ScriptHookVDotNet flag definitions](https://github.com/scripthookvdotnet/scripthookvdotnet/blob/main/source/scripting_v3/GTA/Entities/Peds/PedResetFlagToggles.cs#L542-L547) describe the proximity flag as a **top** check. It cannot locate the bottom. No task is forced and mission restrictions remain in effect.

For a live check, walk straight toward the base, then release the stick if the character stalls. In `native/foot-controls.log`, compare the approach, waiting, attached, top and disabled fields. Confirm the climb visually and check that free walking resumes. The offline test exercises the transition logic only.

### Held object diagnostics

In the same build, a world-object hold with a current physics claim can smooth tiny positional changes. Releasing the grip ends the filter. A lost pose or large discontinuity starts a fresh segment. Raw buttons, rotations, and the game's release rules are unchanged. Up to 12 short relative hand traces per session appear as `PROP_HAND` in the active `xr.log`. Run `python tools/psvr2-release/plot-prop-hands.py xr.log paths.svg` to view the last continuous segment of each trace from the front and above. Orange marks the last recorded hand position. No headset recording is required.

## Mission cameras and Story Mode checks

In the local mission zoom build, open the camera as usual. Push the left stick up to zoom in or down to zoom out. The right stick frames the shot. Existing shutter buttons stay available. No Trainer option is required. The [OpenXR bridge](../code/bridge/mission_camera.h) and [gameplay companion](../tools/psvr2-crouch/Psvr2Crouch.cs) must be updated together. See the checkpoint evidence above for headset observations. The remaining rows describe checks for additional coverage.

| Checkpoint | Status and symptom | What to verify |
| --- | --- | --- |
| Casing the Jewel Store · glasses | Framing and photos worked before this update. [Glasses zoom](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/jewelry_setup1.c#L105057-L105145) now uses the same input as Paparazzo video. | Check both directions inside and at the vent. Take a photo, close the glasses and walk forward. |
| Snapmatic · on foot, including Paparazzo photo tasks | Only left stick Y is redirected in the live preview. | Check zoom, capture, editing and sending. Phone calls and vehicle controls should be unchanged. |
| Eye in the Sky · [helicopter camera](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/carsteal2.c#L129643-L129668) | Only active for a passenger during the scan. | Verify framing and zoom, exit the view and check normal driving controls. |
| Prologue · North Yankton | **Verified on PSVR2** · Hold virtual D-pad Down until Trevor is highlighted, then release the modifier. | Retest on Quest. Normal character switching elsewhere still uses stick direction. |
| Jewel Store Job · showroom | **Retest** · The bridge now follows GTA’s synchronized task and retains real head movement. | Check the legs, camera, and walking after several cases. |
| Paparazzo · borrowed video camera in [The Sex Tape](https://www.gtabase.com/grand-theft-auto-v/strangers/paparazzo-the-sex-tape) | Player confirmed zoom worked before this update. | At the filming objective, GTA opens the view automatically. Pan and tilt with the right stick. Zoom with left stick up/down. Check that walking resumes when filming ends. |

On foot, the story origin check runs after startup, changes of character, large relocations and the return of control. It looks for sustained disagreement between the player, stereo midpoint and tracking displacement. A quiet interval on the controls allows one host recenter per incident. A successful recovery should show normal offsets again in `native/story-interactions.log` after the `STORY_ORIGIN` receipt in `xr.log`. Check that room movement alone causes no reset. A character actually spawned inside collision geometry needs separate investigation.

During a cabinet smash, the bridge uses the actor’s horizontal position and real head motion to place both eyes and hands. It smooths the initial scripted repositioning, buffers logs and defers any automatic recenter until after the scene. Compare `raw_m`, `shown_m`, `hip_m`, `feet_z` and `peakFrameGap_ms` in `native/story-interactions.log`. The peak measures the gap between sampled bridge frames, including application stalls.

The [Prologue’s opening stage](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/prologue1.c#L97774-L97792) restricts walking. The [tutorial prompt](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/prologue1.c#L111718-L111760) is separate from the visual post-processing effect. With a virtual Down hold of 400 ms the companion supplies the [selector’s horizontal axis](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/selector.c#L989-L1024). Check for the character change after release. A positive control setter alone does not establish a switch.

During the Paparazzo 2 filming prompt check that the theatre screen follows camera tilt, pan and zoom. Session `20261215T041107-eca34428dc16` showed FOV changing from 45° to 7.5° while the headset remained in WORLD. Verify `MISSION_VIDEO submitted` with changing FOV in the activation's `xr.log`, alongside visual confirmation in the headset. The bridge takes the mission camera's transform and FOV for each stereo pair and leaves the normal headset view active outside filming.

For the glasses, phone or helicopter camera, compare `zoom`, `sent` (mask 4 for zoom), `padZoom`, `fov` and `lensSent` in `native/story-interactions.log`. Compare the result with `MISSION_VIDEO submitted` in the active `xr.log`. A changing script FOV alone does not establish what appeared in the headset.

The showroom and video mission write `native/story-interactions.log`. Check whether the script requested a view, which camera rendered, and whether stick movement changed the view. The [showroom script](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/jewelry_heist.c#L125823-L125862) checks proximity, heading and availability. The [video script](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/paparazzo2.c#L53313-L53354) takes control during the camera handoff. A successful input call alone does not establish that an objective advanced.

## Player reports

| Checkpoint | Status and symptom | What to verify |
| --- | --- | --- |
| [Nervous Ron](https://www.igta5.com/mission-nervous-ron) · Trevor on the plane wing | **Open** · The view stays in third person. The aiming dot is missing and the player cannot tell where the shots go. | Record the camera and reticle separately during the change from the cutscene to the interactive wing sequence. Check the later transition to piloting, too. |
| [Three’s Company](https://www.igta5.com/mission-threes-company) · first switch to Franklin | **Open** · The scripted rooftop view does not enter the scope. | Compare the first switch with the later return to Franklin. Check that the scripted view opens and closes at the correct switches. Track the helicopter separately below. |
| [By the Book](https://www.igta5.com/mission-by-the-book) · switch to Michael at the overlook | **Open** · The player cannot enter the scoped view using VR controls. | Check whether the mission requests the view automatically or waits for a player action. Verify each return to Michael. |
| [Did Somebody Say Yoga?](https://www.igta5.com/mission-did-somebody-say-yoga) and other activity prompts | **Open** · Some displayed inputs do not match what the controllers do. | Check the two stick positions and the breathing prompts separately. Record which on-screen prompt fails, including whether a stick or trigger is already held. |

## Shared Story Mode controls

The local build `1.0.5-psvr2.8-story-controls-local` checks the running script, then looks for the actual player animation or character selection prompt. The mission names below are checkpoints for live testing. The build passed offline replays. Each new checkpoint still needs headset verification.

| Situation | Behavior | What to verify |
| --- | --- | --- |
| Fixed interactions | The train car in Chop, locked doors in Complications, bucket and mop pickups in Fire Crew, and laboratory fixtures in Monkey Business share the horizontal actor reference. The bridge keeps real head movement and uses the same position for both eyes and hands. | Walk past the object first. The correction should start only on the matching clip. Check that the next step is responsive. |
| Interactive and moving scenes | Window entry, mopping, crane controls, the paired scenes in Fresh Meat and Reuniting the Family, and the laptop transition in The Big Score keep GTA’s stick input and scripted camera. Vehicle and attached actors are excluded from the fixed reference. | Check for working task inputs and ordinary walking after the animation. Yoga and the Roof Entry computer have no new input mapping. |
| Return to walking | A stationary clip may filter walking for at most four seconds. When it ends, the stick returns immediately. Outside the showroom the view can continue settling for up to 1.2 seconds. A pending recenter is canceled on entry and reevaluated after handback. | In `native/story-interactions.log` compare `clip`, `walkLock`, `follow`, `control`, the actor and the next origin sample. A normal return should need no recenter. |
| Character selection | Hold virtual D-pad Down, keep the modifier held, point the right stick at the character, then release the modifier. The Prologue tutorial alone can select Trevor after a 400 ms hold. | Check the selector log and the actor after release. A pause, actor change, stale confirmation or lost tracking should release the selector. |

Outside the tutorial the companion accepts the selector effect with Down, a recognized mission prompt with the physical Down gesture, or 200 ms of held and enabled Down in a listed switching mission. The fallback applies to the Jewel Store, Marriage Counseling, both Big Score variants, The Merryweather Heist offshore, Lamar Down and Three’s Company. The player chooses the direction. The showroom retains its own location limits and case button logic. Paparazzo 2 retains its filming controls.

The previous build recorded a change to Trevor after release in session `20261215T094037-d0565abd911c`. Across 53 showroom animation samples, peak horizontal distance was 3.86 m before correction and 0.058 m after correction. These are positional measurements from that session. They cannot establish headset comfort or confirm a new mission.

## Where to test next after the Jewel Store and Prologue

**Start with Chop, The Bureau Raid (Fire Crew), and The Big Score (Subtle).** They exercise three different transitions. A positive result on one does not establish coverage of the other two.

The checkpoint review covered 87 [publicly decompiled story, setup and activity scripts](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/tree/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts). The installed game can differ. The scan found 35 files that directly put the current player in a synchronized scene, 28 that read character-switch input 19 and 13 that explicitly disable a walking axis. The groups overlap. Shared functions can inflate counts and scripts that refer to the player through a local variable can escape a direct match. The checkpoints below were inspected individually.

### Player position and return to walking

| Priority | Mission and checkpoint | What makes it useful | What to check |
| --- | --- | --- | --- |
| First | **Chop** · train yard | The [door interaction](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/franklin0.c#L117410-L117545) takes control, walks Franklin to a fixed position and coordinates him with the door and handle. | Open two different cars. A short guided step is expected. Check that the view stops with Franklin, his feet stay under him and walking resumes between doors. |
| First | **The Bureau Raid, Fire Crew** · janitor sequence | The script uses [bucket pickups](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/agency_heist3a.c#L137973-L138007), [four mop directions with matching camera clips](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/agency_heist3a.c#L138441-L138517) and [put-down scenes](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/agency_heist3a.c#L138883-L138907). It reads action 226, while the Jewel Store uses 225 on gamepad. | Compare the first and third cleaning spots. Check for accumulating displacement, a sudden pull when changing direction or a stick that stays suppressed after dropping the bucket. |
| Next | **Complications** · entry to Michael’s house | Franklin has separate synchronized [window entry](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/armenian3.c#L105407-L105427) and [locked-door](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/armenian3.c#L107206-L107236) animations. | Compare the view and first normal step indoors with the approach outside. |
| Next | **Scouting the Port** · crane | [Entry](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/docks_setup.c#L115907-L115956) and [exit](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/docks_setup.c#L113155-L113237) change who controls Trevor and which camera renders. | Check for a seated offset persisting after he stands up. Check that walking returns when the scripted camera finishes. |
| Next | **Monkey Business** · laboratory | The [door control](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/fbi5a.c#L128625-L128656) and [sample pickup](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/fbi5a.c#L126028-L126045) align Michael to separate fixtures. | Compare the end of each interaction. Record whether the camera keeps moving with the player stationary. |
| Follow-up | **Reuniting the Family** · Lazlow sequence | Michael enters a [scripted loop, exit animation and control restoration](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/family6.c#L129013-L129163). | Look for an offset that survives the exit or a button that repeats after control returns. |
| Follow-up | **Fresh Meat** · slaughterhouse, before the getaway | A [paired scene](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/michael2.c#L51372-L51392) positions both Franklin and Michael. | Check the view relative to the controlled character before approaching a vehicle. This isolates body alignment from passenger behavior. |

### Character selection and scripted views

| Priority | Mission and checkpoint | What to check |
| --- | --- | --- |
| First | **The Big Score, Subtle** · traffic control | The [Franklin prompt](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/finale_heist2a.c#L133380-L133397) and [laptop scene](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/finale_heist2a.c#L131289-L131315) are separate. Check the wheel remains open, release selects Franklin, then the laptop accepts input. If the actor changed, diagnose the laptop separately. |
| First | **The Merryweather Heist, Offshore** · helicopter and submarine | The [switch reminders](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/docks_heistb.c#L116544-L116564) depend on the current character. The mission checks [both the initial press and the held state](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/docks_heistb.c#L115810-L115863). Check both directions. A forced selection of Trevor would break the reverse switch. |
| Next | **The Big Score, Obvious** · Trevor prompts | The script requests [Trevor in one stage](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/finale_heist2b.c#L109433-L109454) [and again later](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/finale_heist2b.c#L123583-L123610). Compare each prompt with the character actually controlled after release. |
| Next | **Lamar Down** · sawmill | The [switch prompt and available characters](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/franklin2.c#L124973-L125012) depend on player position. Check selection when first arriving and again once the group moves. |
| Next | **Three’s Company** · helicopter | The script [checks the held switch control and branches by selected character](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/fbi2.c#L107455-L107495). Distinguish a closed wheel from a successful switch followed by the wrong camera. |
| Next | **The Bureau Raid, Roof Entry** · computer | The [focus camera](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/agency_heist3b.c#L117289-L117337) can restrict walking, suppress first person and read a separate pair of axes. Verify cursor response while focused and walking after leaving. |
| Separate input issue | **Did Somebody Say Yoga?** · poses and breathing | The script reads [four stick axes](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/family5.c#L104310-L104326) and [two simultaneous inputs](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/family5.c#L103664-L103681). Record whether the pose or the breathing step fails. Recentering will not restore a missing input. |
| Separate camera issue | **Nervous Ron** · boarding the plane | The [player animation and animated camera](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/trevor2.c#L109566-L109589) start together. Check where first person resumes. The player is on a moving platform, so a fixed showroom reference is inappropriate. |

### How to distinguish the failure

- **Wheel closes as the stick moves.** Compare virtual Down, the [bridge’s held state](../code/bridge/psvr2_input.h#L43-L68), the [companion’s selection rules](../tools/psvr2-crouch/Psvr2Crouch.cs#L2535-L2587) and the [selector axes](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/593b204719dbeb519418390523f1ba8e4942d8d6/decompiled_scripts/selector.c#L989-L1025). Verify a character change after release. Only the [Prologue tutorial](../tools/psvr2-crouch/Psvr2Crouch.cs#L2499-L2534) currently supplies a destination on a held Down input.
- **Walking stops.** Check whether the mission has disabled movement or started a guided step. Look for movement that continues after the actor stops or input that stays disabled once the task ends. Record the checkpoint, character and controller.
- **Feet or view stay displaced.** Compare actor position, real headset travel, stereo midpoint and pelvis before, during and after the scene. Note whether a single manual recenter corrects both view and body. The [shared adjustment](../code/bridge/story_cabinet.h) logs raw and corrected horizontal distances for confirmed stationary interactions.
- **The character changes but the screen or controls do not.** Track the new actor, the active camera and the specific input group separately. The Prologue and showroom corrections do not apply to scripted cameras.

## Potential exposure

| Checkpoint | Risk | Why it is on the list |
| --- | --- | --- |
| [Fresh Meat](https://gta.fandom.com/wiki/Fresh_Meat_%28mission%29) · escape from the slaughterhouse | **High** | The Coquette and Feltzer both use the updated low front passenger layout. Record the playable character, seat and whether the model stays visible across the handoff. |
| [The Bureau Raid — Roof Entry](https://www.gtabase.com/grand-theft-auto-v/missions/the-bureau-raid-roof-entry) · getaway | **Medium** | Both the ambulance and Burrito use the updated van layout. Confirm who occupies the front passenger seat and whether the player controls that character. |
| [The Big Score — Obvious](https://www.igta5.com/mission-the-big-score) · getaway car | **Medium** | The Gauntlet uses the updated low layout. The chosen vehicle and the player's seat determine coverage. Record both before comparing this with the Bison. |
| [Derailed](https://www.powerpyx.com/gta-v-derailed-gold-medal-walkthrough/) · river escape | **Separate vehicle type** | Michael pilots the boat while Trevor rides as a passenger. The car input change does not cover the boat. |
| [Three’s Company](https://www.igta5.com/mission-threes-company) · helicopter extraction | **Separate vehicle type** | Trevor pilots while Michael rides in the helicopter. This phase uses a different camera and role from Franklin’s rooftop sequence. |

## Passenger coverage in the local build

The player reports that passenger controls now work in Marriage Counseling. Build `1.0.5-psvr2.8-passenger-layouts-local` keeps the desktop OpenXR bridge and trainer and adds the bounded vehicle reload path and the expanded passenger layouts. The mission camera experiments remain separate.

The [launcher provider](../code/suite/src/Engine/MgReceiverContent.cs) reads the verified Legacy layout from the local game or the earlier Bison profile file. It builds the overlay for that launch and leaves the originals untouched. If another enabled content mod supplies `common:/data/ai/vehiclelayouts.meta`, its layout takes priority. A different source hash skips this overlay.

The [offline layout check](../tools/psvr2-release/verify-passenger-layouts.py) compared all original named records. The only altered references are the front right seats in 14 layouts covering 129 car models in the installed base vehicle list. The cargo plane also uses the van layout, so it inherits that seat animation. Boat, helicopter, driver and rear passenger controls are unchanged. Live verification of the other front passenger layouts is pending.

## Investigation notes

- **Seat changes.** Car passengers share the input fix. Only the selected front passenger layouts have the right-hand animation change. Record character, seat, vehicle and controller before and after each transition.
- **Scripted cameras.** The [glasses sequence](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/jewelry_setup1.c#L104131-L104154) uses context action 51 to open the view. The [shutter](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/jewelry_setup1.c#L104415-L104449) checks group 2 action 201 in gamepad mode and 24 in keyboard/mouse mode. Check the input mode at the instant of the press. A global trigger remap could affect other activities.
- **Phone photos and video.** The [phone app](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/appcamera.c#L1896-L1907) uses [phone Select](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/standard_global_init.c#L122-L124). The zoom update preserves phone selection and shutter handling. The [video sequence](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/paparazzo2.c#L1539-L1555) uses [framing and zoom](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/paparazzo2.c#L1685-L1708) without a shutter action.
- **Scripted views.** On each switch in Three’s Company and By the Book, record the new character, when control returns, the requested camera, the rendering camera and the first visible frame. Compare those times with `SCOPE_SCENE` in the bridge log. The [frame submission code](../code/bridge/frame_finish.inl) reports an already active panel to the [bridge](../code/bridge/session.h). The [gameplay companion](../tools/psvr2-crouch/Psvr2Crouch.cs) checks that flag and player control before updating the view. The flag alone cannot establish whether the mission requested the view during a switch.
- **Activity controls.** [Yoga](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/yoga.c#L90864-L90878) reads both sticks through script axes 218–221. Compare those values with the raw sticks and any movement, crouch or D-pad actions in the same frame.
- **Results.** Check the [mission results handler](https://github.com/calamity-inc/GTA-V-Decompiled-Scripts/blob/senpai/decompiled_scripts/mission_stat_watcher.c#L1121-L1135) and the session's `native/foot-controls.log`. A logged submission of 215 or 216 shows what the bridge sent. Verify the on-screen change as well.

If a checkpoint blocks progress, the documented fallback is **F10** to switch to flatscreen, then a keyboard and mouse or gamepad for that step. Press **F10** again to return to VR. Record that as a workaround.

## Record a retest

| Build and controller | Mission, checkpoint and role | Prompt and input | Observed result and evidence | Status |
| --- | --- | --- | --- | --- |
| | | | | |
