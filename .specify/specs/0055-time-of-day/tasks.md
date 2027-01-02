# Tasks: 0055 - Time of day

Milestone: M52
Feature-ID: F5501
Status: APPROVED

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0059](../../../docs/decisions/ADR-0059-time-of-day.md) apply throughout.
- M, MG, U, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Set the hour and let it pass.
  Weight: heavy
  Host: any
  Depends on: none
  Requirements: spec.md R1, R2, R7, R10; D1
  Scope: `TimeOfDay` with the paths of sun and moon, scene version 11 with its migration and the fields of the adaptive exposure (unused until T004), the sun that follows the clock, the section in the Sky panel, commands, undo, Play and Stop.
  Read: engine/world/include/aurore/world/sky_settings.hpp, engine/world/include/aurore/world/weather.hpp, engine/scene_io/include/aurore/scene_io/scene_migration.hpp, editor/scene_clock.hpp, editor/sky_panel.hpp, editor/sky_authoring.hpp, editor/light_feed.cpp, ADR-0033 sections 5 and 6.
  Acceptance: The hour moves the sun, with one undo step per drag. In Play it passes at the set speed, together with the weather, and Stop brings back the authored hour. Save, load, Play and Stop keep every value. A broken value is reported with its cause. Scenes of version 10 load with the same values, and the 22 golden cases change no pixel.
  Validation: M with -L world, -L scene_io and -L editor, MG, U, P.
  Evidence: 2026-12-29 at `8cfa2806`, macos-debug on the M2 Pro: the 1127 tests of world, scene_io and editor pass. `golden compare`, twenty-two cases one at a time: grass 144, grass_low 125, foliage 2 and particles_rain 3 pixels, inside their Mac limits (KI-0029), the others identical; it passes with shader validation too. Every log has validation on and only the known import warnings.
  Editor on a copy of `sky_scene`, through the CLI, clean logs: hours from 6:30 to 17:42 move sun and shadows; undo gives back the authored image exactly; an hour of 99 is refused with its cause; Play goes from 16:00 to 17:47 and Stop brings 16:00 back; save and load keep the values; the sun's rotation is locked with the reason and has no handles.
  `9c258e7f` changes two expressions that the Windows compilers refused. The 1127 tests pass again; the images and the editor session were not repeated.
  Not run: a drag of the slider by hand (one undo step per drag is a test), a scene with both weather and time in Play (both read the same clock), Windows (CI builds and tests it, without a GPU).
  PR: https://github.com/etherhum/aurore-engine/pull/120

- [x] T002 — Bring out the moon and the stars.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R2, R3, R4, R10; D1
  Scope: The moon as the second source of the atmosphere and as the key light at night, the handover, its disc with a phase, stars, both behind clouds and fog, the CPU twin, a source for the strength of moonlight.
  Read: shaders/atmosphere_common.slang, shaders/atmosphere_sky_view.comp.slang, shaders/environment_background.frag.slang, engine/scene_renderer/src/features/atmosphere_feature.cpp, engine/scene_renderer/src/scene_logic.cpp (couple_sun_to_atmosphere), shaders/cloud_light.slang, tests/test_atmosphere.cpp.
  Acceptance: At night the moon lights the ground, clouds and fog and casts shadows. Stars show in a clear sky, vanish by day and behind clouds, and do not flicker while the camera turns. In steps of one minute from 17:00 to 7:00 no frame differs from the last by a visible jump. Scenes without a clock change no pixel.
  Validation: M with -L lighting, -L scene_renderer and -L gpu_layouts, MG, U, P.
  Evidence: 2026-12-29, macos-debug on the M2 Pro. At `ea902413`: lighting 304 and scene_renderer 306 tests and `atmosphere_check` with a new dusk case pass; gpu_layouts with shader_system (179) and editor with world (1082) passed at `d12b3c45`, whose shaders are the same. `golden compare` at `d12b3c45`, twenty-two cases one at a time: grass 144, grass_low 125, foliage 2 and particles_rain 3 pixels, as before this task (KI-0029), the others identical; it passes with shader validation too. Logs are clean.
  Editor (Release) on copies of `vegetation_scene` and `cloud_scene`: moonlit ground, fog, clouds and shadows, the disc with its phase, stars behind clouds. Every minute from 17:00 to 7:00 in two directions at fixed exposures: no step stands out from its neighbours. The largest, 60 of 255 levels in one tile of 1/18 of the height, is the fog in front of the rising sun, which brightens over some five minutes. While the camera turns by 16 pixels the light of 145 stars varies by 2.4% (median), their brightest pixel by 34%.
  Limits: with the sun some 9 degrees down the half floats of the scattering lookup lose up to 14% of a channel. A jump of the hour from day to night stays white for seconds at a night's exposure, which the fog's history explains (KI-0034, T003). `a43eb690` renames a variable of `atmosphere_check` and changes two test loops for the Windows checks; the lighting tests and `atmosphere_check` pass again. Not run: Windows (T006).
  PR: https://github.com/etherhum/aurore-engine/pull/121

- [x] T003 — Keep light and shadow steady while the sun moves.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R4, R6, R9, R10
  Scope: When and how the light of the sky is rebuilt under a moving sun, its fade in a clear sky, the edges of the cascades, a new history of the fog when the light of the sky appears (KI-0034) and the new Mac references of the fog cases, the cost per frame.
  Read: engine/scene_renderer/src/features/sky_environment_feature.cpp, engine/scene_renderer/src/features/fog_feature.cpp, engine/scene_renderer/src/scene_logic.cpp (fit_shadow_cascades, same_sky_lighting), KI-0034.
  Acceptance: With a day of two minutes no step shows in the light of the sky and no shadow edge crawls while the camera rests. A dark scene with fog opens dark. The fog cases have new Mac references whose difference is explained, and the other cases change no pixel. The cost of a moving sun is recorded.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: 2026-12-30, macos-debug on the M2 Pro: the scene_renderer (313), shadows (75) and lighting (311) tests and clang-tidy pass at `93dda1fc`. `golden compare` at `d23f3b7a`: twelve cases with fog have new Mac references, the ten others are byte for byte the same. The old ones held the constant light of frame 0: `terrain` had a mean level of 100.2, the new image 104.1 and one 400 frames later 104.2. With shader validation on, the fourteen cases that the Windows set decides stay under the FLIP limit. All logs are clean but for the known import warnings.
  Release editor, consecutive frames of Play with a day of two minutes: at dusk the ground changed by 0.8% in every fifth frame and 0.1% in between, now evenly; dawn, a cloudy dusk and the handover to the moon show no step either. Pixels of `fog_scene` that flicker by more than 8 levels: 1,787 to 152 a frame, and 72 to 1 in a day of an hour. At EV 0 midnight opens dark from its first frame, also after noon or a bright scene. A moving sun costs 0.6 ms at most ([frame times](../../../docs/performance/mac-frame-times.md)).
  Limits: after a jump of the hour one frame still has the old light of the sky. Seven of the twelve cases are not compared with the Windows set until T006 (`windows_pending`). Not run: Windows, and a look by the human (T005).
  PR: https://github.com/etherhum/aurore-engine/pull/122

- [x] T004 — Adapt the brightness to the image.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R5, R7, R9, R10; D2
  Scope: The histogram, the target, limits and speeds, the exposure on the GPU for every pass that exposes, the scaled histories of fog and clouds, an immediate start after a cut, the fields in the Sky panel.
  Read: shaders/layouts/environment.slang, shaders/environment_params.slang (environment_exposure), shaders/post_process.frag.slang, engine/scene_renderer/src/features/post_feature.cpp, engine/scene_renderer/src/features/cloud_feature.cpp, engine/scene_renderer/src/features/fog_feature.cpp, ADR-0033 section 5, ADR-0034 section 2.
  Acceptance: From sun to shade and from day to night the image settles within its limits in the set time, without overshoot, and fog and clouds do not pump. A scene that opens is right in its first frames. The sun in the image or a lamp at night does not make it flicker. Two runs give the same pixels. A fixed exposure changes no pixel.
  Validation: M with -L scene_renderer and -L gpu_layouts, MG, U, P.
  Evidence: 2026-12-30 at `72ab71f1`, macos-debug on the M2 Pro: the 1441 tests of scene_renderer, gpu_layouts, lighting, shader_system, scene_io, world and editor, the 48 hidden GPU cases with shader validation, and clang-tidy pass. `golden compare`, twenty-two cases with a fixed exposure: grass and foliage 4 pixels, inside their limits (KI-0029), the others identical; it passes with shader validation too. Logs are clean but for the known import warnings.
  Release editor, consecutive frames: turning between ground and sky in `fog_scene` and `cloud_scene`, the image settles at the set speeds and never passes its target; so it does from 17:12 into the night. The fog keeps its look while the exposure moves 1.9 EV, as with a near-instant one. Noon, midnight and clouds open right from their second frame, the first within 12%. After a jump between noon and midnight the third frame is right. With the sun in the image no pixel changes by more than 8 levels between frames; with lamps at night the same. Two runs give the same pixels.
  Debug editor with validation: the fields in the panel, Play, a jump to midnight, Stop, undo and save. Cost: 0.2 ms at 1920x1080 ([frame times](../../../docs/performance/mac-frame-times.md)).
  Limits: the fields were changed in the scene file and by tests, not with the mouse. Not run: Windows on a GPU, and a look by the human (T005).
  PR: https://github.com/etherhum/aurore-engine/pull/123

- [x] T005 — Build the day scene and set the look.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R4, R8, R9; D1, D2
  Scope: `day_scene.json`, golden cases at dawn and at night, the final working values, frame times on the M2 Pro, the human's look at a day.
  Read: tests/test_vegetation_scene.cpp, tests/golden/suite.json, docs/performance/mac-frame-times.md (Method), projects/Sandbox/Assets/README.md, plan.md "Human demo".
  Acceptance: The human accepts a whole day in motion and the references, and sees the frame times. Two runs give the same pixels. The demo runs as written.
  Validation: M with -L editor, MG, U, P.
  Evidence: The human watched the demo and accepted the day, both references and the Mac limit of the two new cases on 2026-12-30. At `f872af2f`, macos-debug on the M2 Pro: 1454 tests of editor, world, scene_renderer, lighting, scene_io, shader_system, gpu_layouts and shadows, the GPU cloud case with validation, formatting and clang-tidy pass. `golden compare` passes all 24 cases twice, once with shader validation; `grass` differs by 4 pixels in one run. An editor session with Play, a jump to dusk and Stop has a clean log.
  Same pixels: of three runs each, `day_dawn` is identical and `day_night` differs once, in 1 pixel by 1 level (KI-0029). A fix came with it: at a low sun the clouds' shadows came and went from frame to frame; with 64 steps instead of 20 in scenes with a clock they pass once. Frame times at 1920x1080, clock stopped: 13.7 ms at noon, 15.1 ms at 17:24, 13.9 ms at 22:00 ([frame times](../../../docs/performance/mac-frame-times.md)).
  Limits: no automated test covers the shadow flicker, which was checked in captured frames. Not run: Windows on a GPU (T006), and frame times over a moving day with the final code.
  PR: https://github.com/etherhum/aurore-engine/pull/124

- [x] T006 — Prove it on Windows.
  Weight: heavy
  Host: windows
  Depends on: T005
  Requirements: spec.md R2 to R10
  Scope: The GPU suite, the Windows references of the new cases and of the fog cases that T003 changed, the FLIP comparison with the Mac, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json, KI-0034.
  Acceptance: Cases that T003 did not touch change no pixel. The new and changed ones stay under the FLIP limit and the human accepts them. Vulkan validation is clean. KI-0034 is closed.
  Validation: G, P.
  Evidence: 2027-01-02 at `51fc530`, RX 7900 XTX, Windows 11, msvc-debug; no code changed. The ten golden cases that T003 did not touch change no pixel. The two new and twelve changed ones gave the same bytes in three runs; worst FLIP tile against the Mac set 0.064 (limit 0.075). The human saw them beside the old and the Mac ones: "Accepter et livrer". 1,432 of 1,432 tests with -L world, scene_io, editor, lighting, scene_renderer, gpu_layouts, shader_system and shadows, the hidden [gpu] cases (48, 2 and 2) and `atmosphere_check` with its dusk case pass. No log has a Vulkan validation message.
  Editor on a copy of `day_scene`: hours from 9:00 to 22:00, an hour of 99 refused, undo, redo, save, load, Play into the night, Pause, Step and Stop keep every value. KI-0034 is closed: `spotlight_scene` and a midnight open dark from the first frame. A captured day has no flash; dawn turns pink in about a second, which the human wants so.
  Times on msvc-release at High, 1920x1080: the day scene 2.3 to 2.6 ms, the light of the sky in a day of two minutes 0.18 ms (research.md). Limits: the whole day was sampled every 60 frames and dusk and dawn every 4. Not run: the Hour slider by mouse, clang-tidy and the sanitizers, which CI checks.
  PR: https://github.com/etherhum/aurore-engine/pull/125

- [x] T007 — Converge M52.
  Weight: heavy
  Host: any
  Depends on: T006
  Requirements: spec.md R1 to R10
  Scope: The code against spec, plan and ADR, the full suites of both hosts, the architecture map, the notes for M53 and M25, the human demo.
  Read: plan.md, AGENTS.md sections 3 and 3bis.
  Acceptance: Every requirement has its evidence or a recorded limit. The full CI matrix passed on the converging code. The demo is stated and runs.
  Validation: M, MG, P, a full CI run.
  Evidence: 2027-01-02, `8b4729f`, RX 7900 XTX, Windows 11: R1 to R10 have evidence in T001 to T007; the review, the limits and the notes for M53 and M25 are in plan.md "Convergence (T007)". No code changed since `f872af2f`, which T005 proved on the M2 Pro. ADR-0033, ADR-0034, the architecture map, the readme and the roadmap were corrected.
  msvc-debug: CTest 1797 of 1797, the hidden [gpu] cases (48, 2 and 2) and `atmosphere_check` pass. `golden compare`, all twenty-four cases: no pixel differs. Every log has validation on, without a Vulkan message and with only the known import warnings.
  Demo with its Windows command, then its steps through the CLI: hours to 22:00, an hour of 99 refused, undo, redo, Play from 16:30 into the night, Pause, Step, Stop, save and load; Stop brought back the authored hour. The human accepted the day in T005 and the Windows images in T006. The full matrix runs on the final head and is linked in the PR.
  Limits: the suites of the Mac were not run again here; T005 and the hosted Macs of the CI stand for them, so the Mac has not compared itself with the Windows images of T006 (FLIP 0.064 between the two sets, measured on Windows). Not run: the Hour slider by mouse, the walk into the shade.
  PR: https://github.com/etherhum/aurore-engine/pull/126
