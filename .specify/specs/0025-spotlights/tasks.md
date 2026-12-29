# Tasks: 0025 - Spotlights

Milestone: M23
Feature-ID: F2501
Status: APPROVED

The six tasks of the draft of 2026-12-01 never ran. This ledger replaces them and starts again at T001.

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0058](../../../docs/decisions/ADR-0058-spotlights.md) apply throughout.
- M, MG, U, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Place, aim and save a spotlight.
  Weight: heavy
  Host: any
  Depends on: none
  Requirements: spec.md R1, R2, R3, R10; D2, D3, D4, D5, D6
  Scope: The type `Spot` with its fields, scene version 10 with its migration, the command, menu entry and Hierarchy button, the marker, the outline of the selected light, framing, the amendments of ADR-0009 and ADR-0020. It lights nothing yet, and the light count says so.
  Read: engine/world/include/aurore/world/components.hpp (Light), engine/world/src/fields.cpp, engine/scene_io/src/component_serialization.cpp, engine/scene_io/src/scene_migration.cpp, editor/light_marker.cpp, editor/collider_outline.hpp, editor/menu_bar.cpp, editor/entity_ops.cpp, editor/frame_selection.cpp.
  Acceptance: A spot is created, moved, turned and edited with one undo step per edit, alone and in a group. The outline follows the angles and the range, and the marker can be clicked. Save, load, duplicate, Play and Stop keep every value. An inner angle above the outer one cannot be entered, and a file with one is refused with its cause. Committed scenes of version 9 load with the same values.
  Validation: M with -L world, -L scene_io and -L editor, U, P.
  Evidence: 2026-12-28, M2 Pro, `macos-debug` on this branch. 1,108 tests with the labels world, scene_io, editor and automation passed: every drag on a spot is at most one undo step, a group shares an edit, and the inner angle stops at the outer one. The eight committed scenes load from version 9 with the same values and are saved as version 10. `fog`, `clusters`, `courtyard` and `noon` change no pixel, with clean Metal validation.
  In the live editor on a copy of `fog_scene`, five runs of create, edit, undo, redo, Play, Stop, save and load kept every value (a duplicate's values were checked by the unit test only), and an inner angle of 100 over an outer one of 80 was refused with its cause. The marker, the outline and the count line were read in captures of the window. One earlier run ended with a GPU timeout that did not come back (KI-0033).
  The marker was clicked in the session left open for the human: its log shows a click on the barrel, then one on the cone that selects the spot again. The position was compared with a capture of the same view. Not run locally: Windows, clang-tidy and the sanitizers, which CI checks.
  PR: https://github.com/etherhum/aurore-engine/pull/111

- [x] T002 — Light surfaces with a soft cone.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R4, R7, R10; D2, D3
  Scope: The light record of 64 bytes, the shared falloff with its C++ twin, spots in the light feed and in the cluster culling with its C++ twin, the lit shader, the warning for lights over the limits, the empty light_data.cpp of TD-0011.
  Read: shaders/layouts/lighting.slang, shaders/light_culling.comp.slang, shaders/lit_common.slang (shade_material), editor/light_feed.cpp, engine/scene_renderer/src/scene_logic.cpp (prepare_lights, cluster_range), tests/test_light_data.cpp, tests/test_gpu_layouts.cpp, samples/lighting_demo/main.cpp, KI-0018, TD-0011.
  Acceptance: A spot lights a floor, a wall, the terrain, plants and the character inside its cone only, and its edge goes from sharp to soft with the inner angle. Against the twin, no cluster that a cone reaches is missed, for narrow, wide, near and distant cones. The heat map shows a narrow cone in far fewer clusters than a point light of the same range. The nineteen cases change no pixel.
  Validation: M with -L lighting, -L scene_renderer, -L gpu_layouts and -L editor, MG, U, P.
  Evidence: 2026-12-28, M2 Pro, `macos-debug` on this branch. 1,168 tests with the labels lighting, scene_renderer, gpu_layouts, editor and shader_system passed. No lit place misses its cluster, for cones of 1 to 170 degrees at 0.5 to 280 m. On the GPU the lists of all 3,456 clusters are those of the twin, and so is the falloff at 4,096 places.
  `golden compare`, nineteen cases passed: foliage 2, grass 144, grass_low 125 and particles_rain 3 pixels, as in 0054, the others identical. The rain image is byte for byte that of the code before this task. Only the test for the overlap warning changed after that run; four cases ran again.
  Captures with the sun off: floor, wall, terrain, grass, plants and the mannequin are lit inside the cone only, and the edge is sharp when the angles meet. In the heat map a cone of 15 degrees covers a small patch, a point light of its range nearly the view. The warnings for 64 lights and for more than 32 in a place appear, and a Debug frame stays at 8.4 ms with 63 lights. Metal validation is clean. Not run locally: Windows, clang-tidy and the sanitizers, which CI checks.
  PR: https://github.com/etherhum/aurore-engine/pull/112

- [x] T003 — Show the beam in the fog.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R5, R10; D5
  Scope: Spots and the fog strength in the fog injection and its C++ twin, spots in the light of the particles, a look at a cone of 5 degrees at 20 m and at a moving light, the amendment of ADR-0034.
  Read: shaders/fog_inject.comp.slang, shaders/particles.comp.slang (scattered_light), engine/lighting/src/fog.cpp (fog_point_light_radiance), tests/test_fog.cpp, tests/test_particles.cpp.
  Acceptance: The beam in the fog has the edge of the light on the ground. A fog strength of 0 removes the beam and leaves the ground as bright, and 1 changes no point light. Rain and dust light up inside the cone only. What a thin or a fast beam looks like is recorded.
  Validation: M with -L lighting and -L scene_renderer, MG, U, P.
  Evidence: 2026-12-28, M2 Pro, `macos-debug` on this branch. 439 tests with the labels lighting, scene_renderer, gpu_layouts and shader_system passed. A spot's share of the light in the fog is the falloff of the surfaces at every angle, a strength of 0 gives nothing, and 1 leaves a point light as it was. On the GPU the light in the fog is that of the twin at 4,096 places.
  `golden compare`, nineteen cases passed: grass 142, grass_low 125 and particles_rain 3 pixels, the others identical. `fog`, `clusters`, `particles_rain` and `particles_calm` passed again with Metal's shader validation. Captures at night: the beam ends in the pool on the ground, soft or sharp with it. Strength 0 leaves the pool and no beam, 3 a brighter beam. With the fog strength at 0, rain and dust show inside the cone only. The logs hold known import warnings only.
  A cone of 5 degrees seen from 20 m is one or two cells wide: a soft line, faint at strength 1, that begins a little below the light and shows small steps when it lies across the view. At rest it does not flicker (0.8 of 255 from frame to frame on average, 12 at worst). A cone of 20 degrees that moves at 6 m/s nearly loses its beam (about a seventh of its brightness is left, with a faint trail); a quarter of a second after it stops half is back, after a second nearly all of it. The light on the ground follows at once. Not run locally: Windows, clang-tidy and the sanitizers, which CI checks.
  PR: https://github.com/etherhum/aurore-engine/pull/113

- [x] T004 — Cast shadows on surfaces.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R6, R10; D1
  Scope: `SpotShadowFeature` with its depth layers for meshes, characters and terrain, their place in the frame block, the choice of the lights, the filter and bias in the lit shader, the message for lights without a map.
  Read: engine/scene_renderer/src/features/shadow_feature.cpp, engine/scene_renderer/src/features/cover_feature.cpp, engine/scene_renderer/src/features/frame_view.hpp, engine/scene_renderer/src/scene_logic.cpp (cull_draws, plan_terrain), shaders/frame_block.slang, KI-0005.
  Acceptance: A pillar and the character cast a shadow from a spot, without stripes and without a gap at their feet, for cones from 10 to 150 degrees. With five spots that ask for one, four have it, the fifth lights without it and the editor names it. Moving the camera does not make the choice flicker. A frame without a shadowed spot has no new pass, and the nineteen cases change no pixel.
  Validation: M with -L scene_renderer, -L gpu_layouts and -L editor, MG, U, P.
  Evidence: 2026-12-28, M2 Pro, `macos-debug` on this branch. The tests with the labels scene_renderer, gpu_layouts, editor and shader_system passed. They cover the choice of the four lights and its steadiness, the whole cone inside the map from 1 to 170 degrees, no self-shadow at 2,800 random slopes, one pass per map, none without a shadowed spot, and the names of the lights without a map. `golden compare`: nineteen cases passed, seventeen byte for byte as before this task. Grass is a new image in every run, also before (142 to 144 pixels from its reference), and foliage is the image of T002 (2 pixels).
  Captures in the editor: the pillar, the character and the terrain cast a shadow that begins at the foot, at 10, 45, 90 and 150 degrees, also under a grazing light and beside the sun. With five spots the log names `Beam 5`; along the row it changes once, to `Beam 1`, and a camera that rocks by half a meter does not change it again. Metal's shader validation reported nothing.
  Limits: under a cone of 150 degrees an inner corner shows faint teeth a few centimeters high (KI-0005), and a bias against them opened a gap at the heel. The maps are 1024 texels at every quality, plants cast nothing into them, and the beam in the fog still passes through a pillar: T005. Not run locally: Windows, clang-tidy and the sanitizers, which CI checks.
  PR: https://github.com/etherhum/aurore-engine/pull/114

- [x] T005 — Complete the shadows: fog, plants and cost.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R5, R6, R10; D1
  Scope: Shadows of spots in the fog and on particles, plants in the spot maps, maps that are drawn again only when needed, their size for each quality level.
  Read: engine/scene_renderer/src/vegetation_logic.cpp (add_view_from_above), engine/scene_renderer/src/features/vegetation_feature.cpp, engine/scene_renderer/src/features/cover_feature.cpp (is_due), engine/scene_renderer/src/quality.cpp, shaders/layouts/vegetation.slang.
  Acceptance: A pillar cuts the beam behind it. A tree casts a shadow from a spot. In a scene at rest no spot map is drawn after the first frame, and a moving character has its own drawn again. Each quality level has its map size. The nineteen cases change no pixel.
  Validation: M with -L scene_renderer and -L gpu_layouts, MG, U, P.
  Evidence: 2026-12-28 at 76f4129b on the M2 Pro (Metal, API validation on), whose code 140b974b keeps: macos-debug, 1,106 of 1,106 tests with -L scene_renderer, gpu_layouts, shader_system and editor. They cover: no map drawn at rest, one drawn again for a moving character, the terrain's detail and the quality level, sizes 512/1024/1024/2048. The GPU tests of plants, cover map, particles and scene renderer pass, and the culling shader agrees with its C++ twin for two spots. The golden suite passes: 15 cases change no pixel; grass 144, grass_low 125, foliage 2 and particles_rain 3 pixels, as on this Mac before.
  Editor captures on a Sandbox copy: a pillar cuts the beam in the fog and the light on the floor, a tree and a shelter in the rain cast from a spot, and a moved character's shadow follows. That a scene at rest draws no map is read from the recorded passes of the tests, not from the editor.
  Limits: the plants' shadows from spots hold still in the wind, and a plant beyond its draw distance still casts one. Not run: frame times (T006), Vulkan on a GPU (T007); Windows, the project's tidy targets and the sanitizers are left to CI.
  PR: https://github.com/etherhum/aurore-engine/pull/115

- [x] T006 — Build the night scene and set the look.
  Weight: heavy
  Host: mac
  Depends on: T005
  Requirements: spec.md R8, R9; D1 to D5
  Scope: `spotlight_scene.json`, three golden cases (a beam in the fog, a soft edge, the character's shadow in Play), the final working values, the frame times on the M2 Pro with 0, 4 and 16 spots with and without shadows, the human's look at it.
  Read: tests/golden/suite.json, docs/performance/mac-frame-times.md (Method), projects/Sandbox/Assets/README.md, plan.md "Human demo".
  Acceptance: The human accepts the scene in motion and the three references, and sees the frame times. Two runs give the same pixels. The demo runs as written.
  Validation: M with -L cli, MG, U, P.
  Evidence: 2026-12-29 at 4bb31d58 on the M2 Pro (Metal, API validation on); later commits change a comment and documents. The human was asked to accept the scene, the three references and the frame times, with the demo command, and answered "Accept and deliver" (2026-12-29). macos-debug, 1,017 of 1,017 tests with -L cli, lighting, scene_io, world and character. Golden: the three new cases gave the same pixels in three runs, and 16 of the 19 older ones change none: grass 145, grass_low 125 and particles_rain 3 pixels, within their limits.
  Frame times on macos-release, 1920x1080, High: 2.3 ms with no spot, 2.4 and 2.5 with 4 without and with shadows, 2.7 and 2.8 with 16; [mac-frame-times.md](../../../docs/performance/mac-frame-times.md). The working values stay. The demo command was run and the editor opened the scene; the demo's edits were not replayed step by step.
  Limits: the Windows references wait for T007. A dark scene with fog opens grey for a second and a half (KI-0034, older than this task), so the new still cases capture frame 150. Not run locally: Windows, clang-tidy and the sanitizers, which CI checks.
  PR: https://github.com/etherhum/aurore-engine/pull/116

- [x] T007 — Prove it on Windows.
  Weight: heavy
  Host: windows
  Depends on: T006
  Requirements: spec.md R4 to R10
  Scope: The GPU suite, the Windows references of the new cases, the FLIP comparison with the Mac, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json.
  Acceptance: The nineteen cases change no pixel. The new ones stay under the FLIP limit and the human accepts them. Vulkan validation is clean.
  Validation: G, P.
  Evidence: 2026-12-29 at 32bbf98 on the RX 7900 XTX, Windows 11, msvc-debug. The nineteen earlier cases change no pixel. The three new ones gave the same bytes in three runs; worst FLIP tile against the Mac set (limit 0.075): beam 0.051, edge 0.034, character 0.028. The human saw them beside the Mac ones with the frame times: "Accept and deliver". 1,166 of 1,166 tests with -L lighting, scene_renderer, gpu_layouts, shader_system and editor, the hidden [gpu] cases (47, 2 and 2) and the 16 `[cli]` cases pass. No log has a Vulkan validation message.
  Live, on a copy of the spotlight scene: a spot created, turned, narrowed and made brighter in the fog looked as expected. An inner angle above the outer one was refused, undo and redo worked, and save, load, Play and Stop kept every value. With a fifth shadowed spot the editor named `Soft Lamp`. The commands went through the editor's CLI, not the mouse.
  Times on msvc-release at High, 1920x1080: 0.42 ms with no spot, 0.43 and 0.46 with 4 without and with shadows, 0.47 and 0.50 with 16 (research.md). No fix was needed. Not run: clang-tidy and the sanitizers, which CI checks.
  PR: https://github.com/etherhum/aurore-engine/pull/117

- [x] T008 — Converge M23.
  Weight: heavy
  Host: any
  Depends on: T007
  Requirements: spec.md R1 to R10
  Scope: The code against spec, plan and ADR, the full suites of both hosts, the architecture map, KI-0005, KI-0018 and TD-0011, the notes for M25, the human demo.
  Read: plan.md, AGENTS.md sections 3 and 3bis.
  Acceptance: Every requirement has its evidence or a recorded limit. The daily full matrix passed on the converging code. The demo is stated and runs.
  Validation: M, MG, P, a full CI run.
  Evidence: 2026-12-29, `263879f5`, M2 Pro: R1 to R10 have evidence in T001 to T008; the review, the limits and the notes for M25 are in plan.md "Convergence (T008)". Two comments are the only code changed since T007, which proved Windows. The architecture map, the readme, the roadmap, the feature list, KI-0018 and TD-0011 were corrected; KI-0005 already holds the limit of the spots.
  macos-debug: CTest 1778/1779 before the comments; the golden image check then passed, once `git lfs pull` had fetched the new images, as did the 929 tests of lighting and scene_io after them. The hidden [gpu] cases pass with API and shader validation (47, 16 and 2). `golden compare`, twenty-two cases: grass 142, grass_low 125 and particles_rain 3 pixels (KI-0029), the others identical; worst FLIP tile 0.064; `character_run` 0.221 is reported and does not decide (KI-0032); also with shader validation. Every log has validation on and only the known import warnings.
  Demo in macos-release: its command, then its edits through the CLI: a new spot, narrower, sharp, stronger in the fog with the ground as bright, Play, Stop, undo, redo, save and load with every value kept; an inner angle above the outer one was refused with its cause in the log. The walk through the beam is the golden case `spot_character`. The human accepted the look in T006 and T007. The full matrix runs on the final head and is linked in the PR. Not run: the edits by hand.
  PR: https://github.com/etherhum/aurore-engine/pull/118
