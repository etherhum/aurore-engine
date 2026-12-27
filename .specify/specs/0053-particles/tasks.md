# Tasks: 0053 - Particles

Milestone: M37
Feature-ID: F5301
Status: APPROVED

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0056](../../../docs/decisions/ADR-0056-particles.md) apply throughout.
- M, MG, U, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Save the particles in the scene and its weather.
  Weight: heavy
  Host: any
  Depends on: none
  Requirements: spec.md R7; D1, D6
  Scope: `ParticleSettings` in `world` with its fields, in the scene and in weather states, their blending, scene version 8 with its migration, the "Particles" section with undo and commands, the committed scenes written again. Nothing is drawn.
  Read: engine/world/include/aurore/world/weather.hpp, engine/scene_io/src/scene_migration.cpp, engine/scene_io/src/weather.cpp, engine/world/include/aurore/world/fields.hpp, editor/sky_panel.cpp, editor/weather_authoring.hpp.
  Acceptance: A version 7 scene loads unchanged, with every amount at 0. Settings survive save, load, undo, Play and Stop. A malformed entry gives one warning and is dropped. Amounts are continuous over a weather sequence.
  Validation: M with -L scene_io, -L world and -L editor, P.
  Evidence: 2026-12-27, `b672866e`, M2 Pro, macos-debug: the 1067 tests of scene_io, world and editor pass (migration from 7, round trip, malformed entries, blending, undo, Play copy). clang-format is clean. clang-tidy is left to CI.
  Live editor with Metal validation: the section, `particles.set`, undo, redo, Play, Stop, save and load keep the values; the command is refused while a sequence plays. The three cloud golden cases change no pixel; the others were not run, since nothing is drawn. No Windows run (CI only).
  Found: KI-0031, a crash of M36 when a scene without a sky replaces the cloud scene. Fixed apart, in PR 85.
  PR: https://github.com/etherhum/aurore-engine/pull/84

- [x] T002 — Draw dust and pollen.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R1, R6, R8, R10; D1
  Scope: `ParticleFeature` with its buffers, simulation, own image and drawing, the post pass that puts it over the scene, the `particles` group of the quality profile, a C++ twin of the movement for the tests.
  Read: engine/scene_renderer/src/features/grass_feature.cpp, engine/scene_renderer/src/features/post_feature.cpp, shaders/post_process.frag.slang, shaders/frame_block.slang, shaders/wind.slang, shaders/fog_common.slang.
  Acceptance: Specks drift with the wind, shine against the sun, dim in the shade of a tree and fade into fog and surfaces. Two runs of a scenario give the same image. The twelve present cases change no pixel. Clean API validation.
  Validation: M with -L scene_renderer and -L gpu_layouts, MG, U, P.
  Evidence: 2026-12-27, `44f4277d`, M2 Pro, macos-debug: the 258 tests of scene_renderer and gpu_layouts pass, as do the particle tests of the editor, and the GPU moves the particles like the C++ twin under Metal validation. clang-format is clean. clang-tidy is left to CI.
  Scenarios and a live editor session on a Sandbox copy: the specks drift with the wind, shine towards the sun, and undo removes them. In the shadow of a tree 705 of 3225 speck pixels are darker than without shadows. Two runs of the fog scene are identical; in the vegetation scene 3 pixels differ, with or without particles (KI-0029). No validation message.
  Golden: nine of the twelve cases change no pixel; foliage 2, grass 143 and grass_low 124 stay within KI-0029. All pass again with shader validation. Not run: Vulkan on Windows (T010). The size and number of the specks are working values for T009.
  PR: https://github.com/etherhum/aurore-engine/pull/88

- [x] T003 — See the scene from above.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R5, R10; D4
  Scope: The depth map from above with terrain, objects and plants, its view in the culling of the plants, when it is drawn again, a debug capture. Only scenes that use it pay for it.
  Read: engine/scene_renderer/src/features/shadow_feature.cpp, engine/scene_renderer/src/vegetation_logic.cpp, shaders/vegetation_cull.comp.slang, shaders/layouts/vegetation.slang, KI-0024.
  Acceptance: The map gives the height of ground, roofs and crowns at test points. It does not swim when the camera moves, and is not drawn again while nothing changes. The twelve present cases change no pixel.
  Validation: M with -L scene_renderer and -L gpu_layouts, MG, P.
  Evidence: 2026-12-27, `dd1f4432`, M2 Pro, macos-debug: the 267 tests of scene_renderer and gpu_layouts pass. They cover when the map is drawn again and that a frame without rain, snow or leaves has none. On the GPU, under Metal shader validation, the map gives the height of the ground, the upper of two roofs and a crown at 46 places within 2 mm, and the same heights within 0.2 mm after the camera moved. clang-format is clean. clang-tidy passes on the changed units.
  Golden: nine of the twelve cases change no pixel; foliage 2, grass 143 and grass_low 124 are the counts from before this task (KI-0029). All pass again with shader validation. These runs came before the last change, which only acts when the device refuses the larger plant buffer and has its own test.
  Captures of the map in the vegetation and fog scenes, the second also with rain set: no validation message. Not run: Vulkan on Windows (T010).
  PR: https://github.com/etherhum/aurore-engine/pull/89

- [x] T004 — Let it rain.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R3, R5, R6, R8; D1, D2, D4
  Scope: Streaks with their length from speed and exposure time, their light, the stop at the map from above, splashes where they land.
  Read: research.md (Lagarde), shaders/lit_common.slang (lights).
  Acceptance: Rain leans with the wind and shows against dark and bright backgrounds and near a point light. None falls under a roof, also after a fast turn. Splashes lie on what the rain hits. A weather sequence starts and ends it smoothly.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: 2026-12-27, `a1244c24`, M2 Pro, macos-debug: the 270 tests of scene_renderer and gpu_layouts pass. On the GPU, under Metal shader validation, a storm under a roof changes no pixel, also in the frame after a half turn, and more than 500 without the roof. clang-format and clang-tidy on the changed units are clean.
  Scenarios: streaks lean with the storm's wind, show dark against the sky and bright against the ground, and shine near a lamp at night. Splashes stand on floor and terrain. A weather sequence from overcast to stormy and back brings the rain and takes it away by degrees. Two runs are identical. In a live editor session on a Sandbox copy undo removes the rain. No validation message.
  Golden: nine of the twelve cases change no pixel; foliage 2, grass 143 or 144 from run to run and grass_low 124 stay within KI-0029. All pass with shader validation. Not run: Vulkan on Windows (T010). The size, number and opacity of the drops are working values for T009.
  PR: https://github.com/etherhum/aurore-engine/pull/90

- [x] T005 — Wet the surfaces.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R3, R5, R10; D2
  Scope: The wetness over time, its place in the frame block with the map from above, darker and smoother surfaces in `lit_common.slang` for objects, terrain, plants and grass.
  Read: shaders/lit_common.slang, shaders/terrain.frag.slang, shaders/textured_mesh.frag.slang, shaders/frame_block.slang, research.md (Lagarde, wet surfaces).
  Acceptance: Open ground darkens and shines within the rain and dries after it. Ground under a roof stays dry, with a soft border. Metals do not darken. Without rain no pixel changes, and the time of the main pass is recorded once with and without.
  Validation: M with -L scene_renderer and -L lighting, MG, U, P.
  Evidence: 2026-12-27, `3d64b368`, M2 Pro, macos-debug: the 357 tests of scene_renderer, lighting and gpu_layouts pass. On the GPU, under Metal shader validation, open ground darkens and shines, ground under a roof keeps every pixel, the border between is soft, metal grows brighter, and the dried ground is the dry one again. clang-format and clang-tidy are clean.
  Scenarios: courtyard, fog, terrain, forest and storm wet and dry. The courtyard dries to the image before the rain, with no pixel changed. Live editor session with rain, undo, Play and Stop, no validation message. Main pass at 1920x1080, dry and wet: foliage 2.59 and 3.04 ms, grass 1.41 and 1.72, terrain 2.01 and 2.20.
  Golden: nine of the twelve cases change no pixel; foliage 2 and grass 142 to 145 are KI-0029's noise. grass_low has 125 instead of 124: one pixel, by 1/255, from the shader's new compilation. All pass with shader validation. Not run: Vulkan on Windows (T010). Covered ground fades to wet from 22 to 30 m, where the map ends. The strengths and times are working values for T009.
  PR: https://github.com/etherhum/aurore-engine/pull/91

- [x] T006 — Let it snow.
  Weight: light
  Host: mac
  Depends on: T005
  Requirements: spec.md R4, R5; D1
  Scope: Flakes with their slow fall, swirl and light, and the ready state "Snow". No cover on the ground.
  Read: plan.md "Design", engine/world/src/weather.cpp.
  Acceptance: Flakes swirl with the wind, do not fall under a roof, and show in sun and shade. A change from rain to snow is smooth.
  Validation: M with -L scene_renderer and -L world, U, P.
  Evidence: 2026-12-27, `c6df465d`, M2 Pro, macos-debug: the 886 tests of scene_renderer, world and gpu_layouts pass. On the GPU, under Metal shader validation, snow in a strong wind changes no pixel under a roof, and more than 500 without the roof. clang-format, and clang-tidy on the changed units of the renderer and its particle tests, are clean.
  Scenarios: flakes show in sun, shade and fog, white against the ground and grey against a bright sky. In a sequence from storm to snow the drops thin out while the flakes come in. In a session with shader validation undo brings back the image without snow, and Play and Stop run without a message. Release, 1920x1080, High, courtyard: 0.56 ms of GPU time for all flakes, 0.31 ms for all drops of rain.
  Golden: nine of the twelve cases change no pixel; foliage 3, grass 142 and grass_low 125 stay within the cases' limits. Not run: Vulkan on Windows (T010). The size, number, speed and swirl of the flakes are working values for T009.
  PR: https://github.com/etherhum/aurore-engine/pull/92

- [x] T007 — Let leaves fall.
  Weight: heavy
  Host: mac
  Depends on: T006
  Requirements: spec.md R2, R6, R8; D3, D4
  Scope: Leaves from the crowns near the camera, their turning in the air, landing on the map from above, lying and rising in gusts, their shape, colours and light in the scene pass. Picking ignores them.
  Read: engine/world/include/aurore/world/vegetation.hpp, engine/scene_renderer/src/features/vegetation_feature.cpp, engine/scene_renderer/src/features/mesh_pipelines.cpp, shaders/lit_common.slang.
  Acceptance: Leaves start in crowns, turn as they fall, lie flat on a slope and rise in a gust. None floats, sinks into the ground or appears in view. A scene without trees has none that fall. Two runs give the same image.
  Validation: M with -L scene_renderer and -L editor, MG, U, P.
  Evidence: 2026-12-27, `c6ed786a`, M2 Pro, macos-debug: the 997 tests of scene_renderer and editor pass. On the GPU, under Metal shader validation, 1200 steps over a slope and beside a roof: no leaf is under the ground, floats while it lies, lies across the slope, or changes size at once; none rises in calm air, more than 200 do in a storm, and two runs are equal. clang-format, and clang-tidy on the changed units, have no errors.
  Scenarios: two runs of a gusty scene without grass are equal; with it 11 and 12 pixels differ. In a session, undo gives the image of one that never had leaves, and Play and Stop run without a message. At High, 1920x1080, Debug build: 0.3 ms of GPU time. Picking ignores them by construction, since their pass has no ids; no click was tried.
  Golden: nine of the twelve cases change no pixel; foliage 2, grass 144 and grass_low 125 stay within the cases' limits. Not run: Vulkan on Windows (T010). Sizes, numbers and speeds are working values for T009.
  PR: https://github.com/etherhum/aurore-engine/pull/93

- [x] T008 — Let the character lift leaves.
  Weight: light
  Host: mac
  Depends on: T007
  Requirements: spec.md R2; D3
  Scope: The character's trail, which already bends the grass, pushes leaves near its feet up and aside.
  Read: engine/scene_renderer/include/aurore/scene_renderer/grass_logic.hpp (GrassPusher), editor/editor_app.cpp (grass_pushers).
  Acceptance: In Play, leaves rise beside a walking character and settle behind it. A character at rest moves none. It works without grass.
  Validation: M with -L scene_renderer, U in Play, P.
  Evidence: 2026-12-27, `8de76142`, M2 Pro, macos-debug: the 998 tests of scene_renderer and editor pass; after a last default initializer the 266 of scene_renderer were run again. On the GPU, under Metal shader validation: beside a standing character no leaf rises or vanishes, more than 20 rise beside a walking one, and two runs are equal. The case fails without the rule for the character's body in the ground map. clang-format and clang-tidy have no errors on the changed units.
  Scenario: in Play, without grass, leaves rise beside a character that walks under a tree and settle behind it, without a message of Metal validation. Not run: the golden cases, which have no leaves and no Play; Vulkan on Windows (T010). Reach, speeds and heights are working values for T009.
  PR: https://github.com/etherhum/aurore-engine/pull/94

- [x] T009 — Set the look, with a particle scene.
  Weight: heavy
  Host: mac
  Depends on: T008
  Requirements: spec.md R1 to R4, R8, R9
  Scope: The generated `particle_scene.json` (a small forest with a shelter and a weather sequence), amounts of the ready states and quality levels, golden cases for calm weather, rain and snow with their Mac references, frame times on the M2 Pro.
  Read: tests/golden/suite.json, docs/performance/mac-frame-times.md, the test that generates cloud_scene.json.
  Acceptance: The human accepts dust, leaves, rain, wet ground and snow in motion, and the references. The human sees the frame times.
  Validation: M, MG with the new cases, U watched by the human, P.
  Evidence: 2026-12-27, `6e491fb8`, M2 Pro, macos-debug: the 1177 tests of scene_renderer, editor and world pass, and on the GPU, under Metal shader validation, those of particles, leaves and the map from above. The maintainer watched the scene in a Release editor and accepted the look, the three references and the frame times. clang-format is clean and clang-tidy has no error on the changed units.
  Golden: nine of the twelve earlier cases change no pixel; foliage 1, grass 144 and grass_low 125 stay within KI-0029. Of the new ones calm and snow repeat exactly, and rain differs by up to 10 pixels, by one level; the three allow 50 pixels and 8 levels. A Play sequence through calm, storm and snow runs without a message. Leaves that gathered along the edge of a roof were fixed here.
  Times at High, 1920x1080, with and without particles: calm 17.1 and 16.9 ms, storm 20.9 and 19.0, snow 19.0 and 18.5; every level is in mac-frame-times.md. The scene misses 8.33 ms because of its leafy trees. Not run: Vulkan on Windows (T010).
  PR: https://github.com/etherhum/aurore-engine/pull/95

- [x] T010 — Prove the particles on Windows.
  Weight: heavy
  Host: windows
  Depends on: T009
  Requirements: spec.md R8, R9, R10
  Scope: The GPU suite, the Windows references of the new cases (then remove their `windows_pending` from suite.json), the FLIP comparison with the Mac, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json.
  Acceptance: The twelve present cases change no pixel. The new ones stay under the FLIP limit and the human accepts them. Vulkan validation is clean.
  Validation: G, P.
  Evidence: 2026-12-27, `7ef2d432`, RX 7900 XTX, Windows 11, msvc-debug: the twelve earlier cases change no pixel. The three new ones repeat every byte, also with clobbered memory and async compute on or off; worst FLIP tile against the Mac set: calm 0.064, snow 0.042, rain 0.033. The maintainer saw them beside the Mac ones: "Accept and deliver". The hidden [gpu] cases (44, 2 and 2) and 280 tests of scene_renderer, gpu_layouts and cli pass, clang-format is clean, and no log has a Vulkan validation message.
  Fixed: a shadow map read before anything had drawn it, one pixel of `noon` that the wet branch had changed, and a roof case that depended on the GPU. Live: six weathers, four levels, undo, rain without sun or fog, Play through calm, storm and snow, Stop.
  Times at High with and without particles: calm 3.07 and 3.09 ms, storm 3.58 and 3.39, snow 3.32 and 3.32; every level is in research.md. Not run: the Mac with the changed lit shader (T011). One run of the hot-reload rename case failed under load with "Access is denied"; alone it passed 5 of 5.
  PR: https://github.com/etherhum/aurore-engine/pull/97

- [x] T011 — Converge M37.
  Weight: light
  Host: mac
  Depends on: T010
  Requirements: spec.md R1 to R10
  Scope: Code against spec, plan, tasks and ADR-0056; the full CI matrix; the catalog, the roadmap and the demo.
  Read: plan.md, ADR-0056, constitution section 6.
  Acceptance: No missing requirement or unapproved difference. The full matrix passes on the converging head. The human demo is stated.
  Validation: P, MG (T010 changed the lit shader, which the Mac has not drawn) and a dispatched full CI run.
  Evidence: 2026-12-27, `7196a832`, M2 Pro: R1 to R10 have evidence in T001 to T011; the review, the differences and the limits are in plan.md "Convergence (T011)". One gap was found and fixed: leaves did not start spread after Play and Stop, as the plan asks. A new test covers it. In a replay of Stop after snow, 199 pixels have a leaf's colour 2 s later, as many as before Play; without the fix 81.
  macos-debug: CTest 1679/1679 and the hidden [gpu] cases (44, 16 and 2). `golden compare`, fifteen cases: foliage 2, grass 144, grass_low 125 and particles_rain 3 pixels, the others identical; worst FLIP tile 0.064; also with shader validation. Every log has validation on and only the known import warnings. Two comparisons at once disturb `particles_calm` (KI-0029).
  Demo, by scenario in Debug and Release: Play through calm, storm and snow, Stop. The human accepted the look in T009 and T010. The full matrix runs on the final head and is linked in the PR. Not run: the fix on a Windows GPU; it changes no shader and no frame of a freshly loaded scene.
  PR: https://github.com/etherhum/aurore-engine/pull/98
