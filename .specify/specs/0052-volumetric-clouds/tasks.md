# Tasks: 0052 - Volumetric clouds and weather

Milestone: M36
Feature-ID: F5201
Status: APPROVED

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0055](../../../docs/decisions/ADR-0055-volumetric-clouds.md) apply throughout.
- M, MG, U, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Add a repeating sampler and 8-bit 3D images to the RHI.
  Weight: light
  Host: mac
  Depends on: none
  Requirements: spec.md R10; D7
  Scope: `StaticSampler::LinearRepeat` and `R8G8B8A8_UNORM` in `create_sampled_image`, on Vulkan, Metal and the fakes. Other formats stay refused.
  Read: engine/rhi/include/aurore/rhi/bind_group.hpp, engine/rhi/include/aurore/rhi/descriptor.hpp, engine/rhi/vulkan/src/vulkan_resources.cpp, engine/rhi/metal/src/metal_bind_groups.cpp, tests/gpu_bench.hpp.
  Acceptance: A conformance case writes an 8-bit 3D image in a compute pass and reads it across its border with the repeating sampler. Sizes in bytes follow the format.
  Validation: M with -L rhi and the GPU suite on the Mac with Metal validation; Windows in T011; P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at 7f59bc08: `aurore_gpu_tests "[gpu]"` 38/38 (with the new case: compute write, upload and reads across the border) and `aurore_tests "[gpu][rhi]"` 16/16 with Metal API and shader validation; CTest -L rhi 192/192. Vulkan: compiled by CI only, its GPU run is in T011. No golden run: nothing uses the sampler or the format yet.
  PR: https://github.com/etherhum/aurore-engine/pull/71

- [x] T002 — Save clouds and weather in the scene.
  Weight: heavy
  Host: any
  Depends on: T001
  Requirements: spec.md R7, R8; D5, D5a, D5b, D6
  Scope: Cloud settings, weather states and the sequence in `world` with their fields, the function from time to clouds, fog and wind, scene version 7 with its migration, the committed scenes written again. Nothing is drawn and no editor section.
  Read: engine/world/include/aurore/world/fog_settings.hpp, engine/scene_io/src/fog_settings.cpp, engine/scene_io/src/scene_migration.cpp, engine/world/include/aurore/world/fields.hpp.
  Acceptance: A version 6 scene loads unchanged, without clouds or weather. Both entries survive save and load. A malformed entry gives one warning and is dropped. The function is continuous over a whole sequence and gives the same result for the same time.
  Validation: M with -L scene_io and -L world, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at ff336572: CTest -L "scene_io|world|editor|rhi" 1178/1178. New cases: a version 6 scene loads without clouds or weather, both entries survive save and load, 21 malformed entries give one warning each and are dropped, and the weather is continuous over a whole sequence and equal for equal times. clang-tidy passes on the changed source files. Windows and the sanitizers: CI. No golden run: nothing is drawn, and the six scenes change only their version number.
  PR: https://github.com/etherhum/aurore-engine/pull/72

- [x] T003 — Draw the clouds.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R1, R2, R3, R7, R10; D1
  Scope: `CloudFeature`: map, noises, density and its C++ twin, the march at half resolution with its light, the drawing in the post pass, the drift with the wind, the "Clouds" section with undo, Play and Stop. No history, near volume, shadows or sky light.
  Read: engine/scene_renderer/src/features/fog_feature.cpp, engine/scene_renderer/src/scene_renderer.cpp (begin_frame, add_passes), shaders/post_process.frag.slang, shaders/atmosphere_common.slang, shaders/frame_block.slang, editor/sky_panel.cpp, editor/fog_authoring.hpp.
  Acceptance: Both layers show at noon and at sunset, behind terrain and in front of the sun's disc, and fade into the haze. The shader and its C++ twin give the same density. An edit is one undo step. The nine present cases change no pixel. Clean API validation.
  Validation: M with -L scene_renderer, -L lighting and -L editor, MG, U, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at 973e3a06: CTest -L "lighting|scene_renderer|editor|shader_system" 1067/1067, then the scene-settings drag case with the clouds added. The hidden GPU case finds the density of the shader within 6% of its C++ twin at 512 points. `golden compare`: six cases identical, foliage 2, grass 141 and grass_low 124 pixels, within KI-0029; it also passes with shader validation. All 18 logs: validation on, no diagnostics.
  Live editor on Sandbox copies: both layers at noon and at sunset, across the sun's disc, behind terrain, fading into the haze; Play and Stop; clean log. The pointer edits ran in the Inspector test, not in the live window, which this session could not click. Windows and the sanitizers: CI. No Vulkan GPU run. clang-tidy: one error in test_clouds.cpp, fixed in b6b5e711; that file and the cloud cases then pass.
  PR: https://github.com/etherhum/aurore-engine/pull/73

- [x] T004 — Complete the image over several frames.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R3, R4, R9; D2
  Scope: The history with its movement and limits, the placement of rays when 1 in 4 is marched, the enlargement by depth, the `clouds` group of the quality profile.
  Read: engine/scene_renderer/src/features/fog_feature.cpp (history), engine/scene_renderer/include/aurore/scene_renderer/quality.hpp, research.md (Rockstar, march).
  Acceptance: A camera at rest settles to a still image without grain. A fast turn, a move behind a ridge or leaves, and a cut leave no visible trail. Two runs of a scenario give the same image. The time of each level is recorded once.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at d732c6b9: CTest -L "lighting|scene_renderer|editor|gpu_layouts|shader_system|render_graph|shadows" 1111/1111; clang-tidy and format pass. `golden compare`: six cases identical, foliage 2, grass 145 and grass_low 124 pixels, within KI-0029; an earlier run of the same day also passed with shader validation.
  Scenarios at 1920x1080, High and Low: at rest two frames in a row differ by 0.08 of 255 on average, and two runs are identical. After a turn of 6 degrees a frame and moves behind terrain and leaves (both levels), a cut and a flight (High), no trail shows; at Low the edges just revealed are rough for some frames. Logs clean, also with shader validation. Live: levels, Play, Stop. That an edit drops the history was not looked at.
  GPU ms (march, history), macos-release, display sync off by a temporary patch, medians of 1198 frames, two rounds: Low 0.53, 0.72; Medium 0.71, 0.65; High 1.70, 0.59; Ultra 2.28, 0.56. The clock was not fixed: rounds differ by up to 16%. No Vulkan GPU run.
  PR: https://github.com/etherhum/aurore-engine/pull/74

- [x] T005 — Fill the inside of the clouds.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R3, R10; D1, D2
  Scope: Clouds in the near volume of the fog, also in a scene without fog, and the hand-over to the march.
  Read: shaders/fog_inject.comp.slang, shaders/fog_common.slang, engine/scene_renderer/src/features/fog_feature.cpp (prepare), shaders/post_process.frag.slang (sample_fog_volume).
  Acceptance: The camera flies from the ground through a cloud and above it: no break, ring or doubled density at the hand-over, and shape and light inside. A scene without clouds changes no pixel.
  Validation: M with -L scene_renderer and -L lighting, MG, U with a flight, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at 9e60937c: CTest -L "lighting|scene_renderer|editor|gpu_layouts|shader_system|render_graph|shadows" 1115/1115; clang-tidy and format pass. `golden compare`: seven cases identical, foliage 2 and grass 144, grass_low 124 pixels, within KI-0029; it also passes with shader validation, which compares by FLIP only.
  Flight in macos-release, High, 1920x1080, from 985 to 2110 m in three stretches at 3.5 m a frame, and to 1500 m at 14 m a frame: a frame differs from the mean of its neighbours by at most 0.48 of 255 (3.1 at 14 m). Before the exact view rays the clouds shook by up to 4 pixels. The volume ending at 8, 64 or 128 m changes the image by at most 0.24 of 255 on average. Shape and light show inside, also with a fog, at Low, and with point lights. Live: inside, Play, Stop, ground; log clean.
  GPU ms at 1300 m, macos-release, display sync off by a temporary patch, medians of 600 frames, clock not fixed (injection, integration, march): Low 0.11, 0.04, 0.43; High 0.91 to 1.03, 0.37, 1.46 to 1.60; Ultra 1.39, 0.57, 2.24. No Vulkan GPU run (T011).
  PR: https://github.com/etherhum/aurore-engine/pull/75

- [x] T006 — Let the clouds shade the ground and the fog.
  Weight: heavy
  Host: mac
  Depends on: T005
  Requirements: spec.md R5, R10; D3
  Scope: The shadow map of the clouds and its use for the sun in lit surfaces, terrain, plants, grass, the near volume and the analytic fog.
  Read: shaders/lit_common.slang, shaders/terrain.frag.slang, shaders/fog_inject.comp.slang, shaders/post_process.frag.slang (apply_fog), research.md (Rockstar, shadows).
  Acceptance: Shadows lie under their clouds for a high and a low sun, move with them and do not swim when the camera moves. Fog shows shafts between clouds. Without clouds no pixel changes.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at fc8ca211: CTest -L "lighting|scene_renderer|editor|gpu_layouts|shader_system|render_graph|shadows" 1119/1119; the GPU test compares 512 points of the shadow map with a direct sum of the density (error below 0.15); clang-tidy and format pass. `golden compare`: seven cases identical, grass 144 and grass_low 124 pixels, within KI-0029; it also passes with shader validation (FLIP only).
  Scenarios on a floor of 16 km, High: shadows lie under their clouds with the sun at 89, 45 and 12 degrees and drift with the wind. With the camera at 3.7 m a frame, a frame differs from the mean of its neighbours by 0.29 of 255 (0.37 without clouds); at rest nothing moves. Fog shows shafts. Terrain, plants and grass darken as a cloud passes. Live: Low, Ultra, High, Play, Stop; logs clean, also with shader validation.
  GPU ms of the map with its blur, macos-release, display sync off by a temporary patch, medians of 600 frames, clock not fixed: Low 0.23, Medium 0.39, High 0.58 to 0.64, Ultra 1.04. No Vulkan GPU run (T011).
  PR: https://github.com/etherhum/aurore-engine/pull/76

- [x] T007 — Light the scene with the cloudy sky.
  Weight: heavy
  Host: mac
  Depends on: T006
  Requirements: spec.md R6; D4
  Scope: Clouds in the source cube of the sky's environment, and its repeated rebuild in slices while they move.
  Read: engine/scene_renderer/src/features/sky_environment_feature.cpp, shaders/atmosphere_sky_cube.comp.slang, ADR-0033 section 4.
  Acceptance: A covered sky darkens and greys ambient light and reflections. No jump shows while clouds pass. The added time per frame is recorded.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at 3f930efa: CTest -L "lighting|scene_renderer|editor|gpu_layouts|shader_system|render_graph|shadows" 1120/1120; the GPU cloud test, clang-tidy and format pass. `golden compare`: foliage 2, grass 144 and grass_low 124 pixels, the others identical, within KI-0029; it also passes with shader validation (FLIP only).
  Scenarios, macos-release: a closed cover leaves a shaded wall 0.34 of its light and less blue (blue/red 0.86, 0.97 without clouds); reflections show the clouds. Flying 5 m a frame through clouds in fog, a frame differs from the mean of its neighbours by at most 0.44 of 255 at High and 0.48 at Low (4.8 and 5.7 without the fade); wind of 100 m/s at Low 0.013; still clouds 0. Live: Low, Ultra, High, Play, Stop; log clean, also with shader validation.
  GPU ms added per frame while clouds move, display sync off by a temporary patch, 500 frames, clock not fixed, mean and 95th percentile: Low 0.41 and 1.54, Medium 0.38 and 1.35, High 0.51 and 1.08, Ultra 0.80 and 0.97. No Vulkan GPU run (T011).
  Also, at 9687c2e4: the viewport's list of GPU times, whose rows came and went with the rebuild's steps, shows the mean of 60 frames and one row for the sky's light. CTest -L editor 777/777, clang-tidy and format pass; eight captures in flight through clouds in fog show a steady list.
  PR: https://github.com/etherhum/aurore-engine/pull/77

- [x] T008 — Add the thin high clouds.
  Weight: light
  Host: mac
  Depends on: T007
  Requirements: spec.md R1, R2; D1
  Scope: One flat layer at 8 km with its own map, coverage setting and the light of the other clouds, also in the sky light.
  Read: research.md (Rockstar, thin high clouds), plan.md "Design".
  Acceptance: Thin clouds show between and above the others, take the colour of a low sun, and move with the wind. Coverage 0 costs nothing.
  Validation: M with -L scene_renderer, U, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at 8a9cf573: CTest -L "scene_renderer|lighting|gpu_layouts|shader_system|editor" 1088/1088, with the GPU cloud test, which compares the pattern with its CPU reference; clang-tidy and format pass. `golden compare`: foliage 2, grass 143 and grass_low 124 pixels, the others identical, within KI-0029.
  Scenarios: coverage 0.25, 0.6 and 1 alone and above cumulus; the sun at 60, 3 and 0.5 degrees, where they turn orange; wind of 150 m/s moves them; a flight from 7 to 9 km through the layer. Logs clean, the flight at High and a view at Low also with shader validation. The final look is T010's.
  Cost: at coverage 0 no pass, no lookup and no image (test); at 0.6 the march at High takes 1.53 to 1.79 ms, 1.48 to 1.78 without, means of 60 frames in the editor. Alone in the sky they skip the shadow map. No Vulkan GPU run (T011).
  PR: https://github.com/etherhum/aurore-engine/pull/78

- [x] T009 — Change the weather.
  Weight: heavy
  Host: mac
  Depends on: T008
  Requirements: spec.md R4, R8; D5, D5a, D5b
  Scope: The five ready states, the "Weather" section with undo, commands to choose a state, the sequence in Play, drift that adds up frame by frame, histories that survive a transition.
  Read: engine/lighting/src/fog.cpp (fog_history_usable, fog_noise_offset), shaders/wind.slang, editor/play_session.hpp, editor/fog_authoring.hpp, editor/scene_clock.hpp.
  Acceptance: In Play the sky goes from clear to overcast and back; clouds, fog, plants, shadows and ambient light change without a jump or flicker. Stop restores the scene. The same clock gives the same frame. A scene without weather changes no pixel.
  Validation: M with -L world, -L editor and -L lighting, MG, U, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug at a3e6d2d3: CTest -L "world|lighting|editor|scene_renderer|gpu_layouts|shader_system" 1246/1246; clang-tidy and format pass. `golden compare` passes: foliage 2, grass 145 and grass_low 124 pixels, the others identical (KI-0029). At f1810241 `atmosphere_check` passes: the drifted fog matches its CPU reference.
  Play from clear to overcast and back in 4 s changes, sky and vegetation scenes, a frame every 4 to 9: nothing jumps; the fastest change is the clouds covering the sun, over some 8 frames, seen frame by frame. Two runs give identical frames (4 compared). Stop gives the scene back. Logs clean, a run to stormy also with shader validation.
  Live editor: the section, `weather.choose`, undo, Play and Stop; `weather.next` is refused while a sequence plays. The cloud map, made again each frame of a change, takes 0.085 ms. The states' final look is T010's. No Vulkan GPU run (T011).
  PR: https://github.com/etherhum/aurore-engine/pull/79

- [x] T010 — Set the look, with a cloud scene.
  Weight: heavy
  Host: mac
  Depends on: T009
  Requirements: spec.md R1, R2, R4, R8, R9; D1, D8
  Scope: The generated `cloud_scene.json` (the terrain under clouds, with a sequence), the ready states and quality levels, golden cases at noon, at sunset and inside a cloud with their Mac references, frame times on the M2 Pro.
  Read: tests/golden/suite.json, docs/performance/mac-frame-times.md, tests that generate terrain_scene.json.
  Acceptance: The human accepts the five states in motion and the references, beside photographs or images of Red Dead Redemption 2 kept outside Git. The human sees the frame times of the cloud scene and of a forest under clouds, and decides whether a goal is needed.
  Validation: M, MG with the new cases, U watched by the human, P.
  Evidence: 2026-12-26, M2 Pro, macos-debug: CTest -L "world|lighting|editor|scene_renderer|gpu_layouts|shader_system" 1249/1249, the `[cli]` cases, clang-tidy and format pass. At c367b652 `golden compare` passes the 12 cases: foliage 2, grass 143 and grass_low 124 pixels (KI-0029), the others identical. The new ones have no Windows image yet (`windows_pending`, T011).
  The sequence of `cloud_scene.json` played once through its five states on macos-release: log clean, ten frames looked at. The third case is beside a cloud, partly in its edge, so that the image shows more than grey.
  1080p, High: cloud scene 4.6 to 6.3 ms, forest under clouds 8.2 to 10.5 ms (6.7 without weather); 2462x1184 not measured. The human accepted the five states, the three references and no goal for now on 2026-12-26 ("Accept and deliver"). No Vulkan GPU run (T011).
  PR: https://github.com/etherhum/aurore-engine/pull/80

- [x] T011 — Prove the clouds on Windows.
  Weight: heavy
  Host: windows
  Depends on: T010
  Requirements: spec.md R9, R10
  Scope: The GPU suite with T001's case, the Windows references of the new cases (then remove their `windows_pending` from suite.json), the FLIP comparison with the Mac, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json.
  Acceptance: The nine present cases change no pixel. The new ones stay under the FLIP limit and the human accepts them. Vulkan validation is clean.
  Validation: G, P.
  Evidence: 2026-12-27, RX 7900 XTX, Windows 11, msvc-debug, engine code of 8ffe678b (no code changes): `golden compare`, the nine earlier cases 0 changed pixels. FLIP of the new images against the Mac set, worst tile: `clouds_noon` 0.061, `clouds_sunset` 0.030, `clouds_inside` 0.028 (limit 0.075). They repeat every byte, also with clobbered transient memory and with async compute on and off. The hidden [gpu] cases pass (39, 2 and 2), with the cloud and 8-bit 3D image cases; CTest of lighting, scene_renderer, gpu_layouts, shader_system and rhi 425/425, and the `[cli]` cases. Every golden log: validation on, no validation message.
  Flight from 985 to 2035 m through a cloud at 3.5 m a frame: over 147 frames a frame differs from the mean of its neighbours by 0.5 to 0.72 of 255, without a spike. The sequence played once through its five states, and Stop. Live editor: four levels, five states, undo, Play, Stop, a clean exit; no warning in these logs. The pointer was not used by hand. The whole CTest suite, clang-tidy and the sanitizers: CI.
  1080p, High, msvc-release: cloud scene 0.59 to 1.05 ms, forest under clouds 1.43 to 1.74 ms (1.22 without weather); table in research.md, "On Windows (T011)". The human was shown the three images beside the Mac ones and accepted them on 2026-12-27 ("Accept and deliver").
  PR: https://github.com/etherhum/aurore-engine/pull/81

- [x] T012 — Converge M36.
  Weight: light
  Host: any
  Depends on: T011
  Requirements: spec.md R1 to R10
  Scope: Code against spec, plan, tasks and ADR-0055; the full CI matrix; the catalog, the roadmap and the demo.
  Read: plan.md, ADR-0055, constitution section 6.
  Acceptance: No missing requirement or unapproved difference. The full matrix passes on the converging head. The human demo is stated.
  Validation: P and a dispatched full CI run.
  Evidence: 2026-12-27, engine code of 533ecd7b, M2 Pro, macos-debug: CTest 1642/1642 (the golden image check passed on a second run, once `git lfs pull` had fetched the new images). `golden compare`, twelve cases: foliage 2, grass 143 and grass_low 124 pixels (KI-0029), the others identical; worst FLIP tile 0.061; also with shader validation. The hidden [gpu] cases pass (39, 15 with 1 skipped, 2). All 24 golden logs: validation on, only the known import warnings.
  No code changed in this task. R1 to R10 have evidence in T001 to T012; the review, the differences and the limits are in plan.md "Convergence (T012)". The full matrix runs on the final head and is linked in the PR. Windows was proven in T011, on the same engine code.
  Demo, by scenario on macos-release and macos-debug: noon, sunset, beside a cloud, a weather chosen and undone, a sequence shortened to 30 s through its five states in Play, Stop. Nine frames compared, identical in both builds; logs clean. The human accepted the look in T010 and T011.
  PR: https://github.com/etherhum/aurore-engine/pull/82
