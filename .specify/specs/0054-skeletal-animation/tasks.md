# Tasks: 0054 - Skeletal animation

Milestone: M51
Feature-ID: F5401
Status: APPROVED

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0057](../../../docs/decisions/ADR-0057-skeletal-animation.md) apply throughout.
- M, MG, U, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [x] T001 — Import the character and show it at rest.
  Weight: heavy
  Host: any
  Depends on: none
  Requirements: spec.md R1, R8, R10; D1, D4, D5
  Scope: The `engine/animation` module with the types of skeleton and clip, the import of skins, weights and clips, their place in `MeshResource`, one entity per character, the committed file with its licence and materials, small fixtures. Nothing moves yet.
  Read: engine/assets/src/gltf_mesh_importer.cpp, engine/assets/include/aurore/assets/mesh_data.hpp, engine/residency/include/aurore/residency/residency_manager.hpp, editor/asset_import.cpp, projects/Sandbox/Assets/README.md, tests/layering.cmake, KI-0011.
  Acceptance: The character stands in the editor in its rest pose, 1.8 m high, with its colours, from import, browser and thumbnail. Fixtures cover the three samplers, a scaled armature, weights that do not sum to 1, a second set of joints, too many joints and broken data, each with its cause. Static models give the same data as before.
  Validation: M with -L assets, -L residency and -L editor, U, P.
  Evidence: M2 Pro, 2026-12-28, 34a67185, macos-debug: CTest `assets|residency|editor|animation` 928/929; the one failure expected the old wording, and passed in the rerun of the 104 affected cases after its fix. Fixtures cover the three samplers, a scaled and a mirrored armature, odd weights, a second set of joints, 256 and 257 joints, and 29 broken or unsupported files.
  U: a short editor session on a copy: `file.import_mesh` gives one entity with two parts, 1.83 m high. In the sky scene it shows its colours and casts its shadow, and the browser shows its thumbnail. As for every model, import and thumbnail are grey until the project materials are assigned. Validation on, no message. Placing by a drag from the browser was not done by hand; it uses the same snapshot.
  `golden compare`, fifteen cases: the same as before (foliage 2, grass 143, grass_low 125 and particles_rain 3 pixels, KI-0029), the others identical, only the known import warnings. Not run: Windows, Release and clang-tidy (CI). The import takes some 1.8 s in Debug.
  PR: https://github.com/etherhum/aurore-engine/pull/100

- [x] T002 — Move it: preview a clip.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R1, R6, R7, R10; D4, D6
  Scope: Sampling and joint matrices, `SkinningFeature` with its compute pass, the preview in the Inspector with its slider and the command `animation.preview`.
  Read: engine/scene_renderer/src/features/generated_instances.hpp, engine/scene_renderer/src/features/grass_feature.cpp, engine/scene_renderer/src/scene_renderer.cpp (add_passes), engine/residency/src/mesh_upload.cpp, editor/scene_draws.cpp, editor/inspector_panel.cpp.
  Acceptance: Every clip of the character plays in the view, in lit and unlit mode. Two entities with the same model show two poses. On the GPU the moved vertices match a C++ twin. The same clip and time give the same image. A frame without a skinned mesh has no new pass, and the fifteen cases change no pixel.
  Validation: M with -L animation, -L scene_renderer, -L gpu_layouts and -L editor, MG, U, P.
  Evidence: M2 Pro, 2026-12-28, d461e8fd, macos-debug: CTest `animation|scene_renderer|gpu_layouts|residency|editor` 1038/1038, then the 27 Inspector and preview cases with the new Inspector test. `aurore_gpu_tests "[gpu]"` 45/45 with API and shader validation; its new case compares the moved vertices with the C++ twin. A frame without a moved mesh has no "Skinning" pass (CPU test). After the first CI run (missing initializers in two tests, Windows Clang), rerun on the fix: 1029/1029, the GPU twin, and clang-tidy on the 21 changed units.
  U: two editor sessions on a copy, shader validation on, no validation message: the 43 clips give 43 different images in lit and in unlit mode, two characters held two poses, the same clip and time gave the same file, and a playing clip moved. The Inspector shows the section; its slider and button were driven by the test, not by hand.
  `golden compare`, fifteen cases passed: grass 141, grass_low 125 and particles_rain 3 pixels (KI-0029), the others identical, only the known import warnings. Not run: the second comparison with shader validation, Windows and clang-tidy (the last two in CI).
  PR: https://github.com/etherhum/aurore-engine/pull/101

- [x] T003 — Fit it into the scene.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R5, R10; D6
  Scope: Bounds from the joints, culling per view and cascade, framing, the pose in the map from above, proofs for shadows, wet surfaces, fog and picking.
  Read: engine/scene_renderer/src/features/cover_feature.cpp, engine/scene_renderer/src/features/shadow_feature.cpp, engine/scene_renderer/src/scene_logic.cpp (cull_draws), editor/frame_selection.cpp, editor/viewport_pick.cpp.
  Acceptance: The bounds contain every moved vertex in all clips. A raised arm casts its shadow, can be clicked and does not vanish at the edge of the view. Rain stops on the moved body and wets it, and fog covers it. At rest the map from above is drawn at most ten times per second.
  Validation: M with -L animation, -L scene_renderer and -L editor, MG, U, P.
  Evidence: M2 Pro, 2026-12-28, bcb4570e, macos-debug: CTest `editor` 798/798, `animation|scene_renderer|assets` 588/589 (the new map test lacked real buffers), then `animation|scene_renderer` 296/296 with it fixed. The bounds hold every vertex of the 43 clips at four times each and are at most 15 cm looser than the exact box. A changing pose draws the map 8 to 10 times in a second. `aurore_gpu_tests "[gpu][skinning]"` 2/2 with shader validation: the entity id that a click reads and the height in the map are where the joints put the mesh, and not where it is stored.
  U: one editor session on a copy, shader validation on, no validation message: a raised arm casts its shadow and stays at the edge of the view, framing goes from 0.91 m standing to 0.12 m lying, rain makes the body shine, fog covers it. No click by hand in the view; the dry ground under an arm was too faint to judge by eye, so the GPU case stands for it.
  `golden compare`, fifteen cases passed: foliage 2, grass 144, grass_low 125 and particles_rain 3 pixels (KI-0029), the others identical, only the known import warnings. Not run: the second comparison with shader validation, Windows.
  PR: https://github.com/etherhum/aurore-engine/pull/102

- [x] T004 — Save the animator and the new speeds.
  Weight: heavy
  Host: any
  Depends on: T003
  Requirements: spec.md R6, R10; D2, D3, D5, D7
  Scope: The `Animator` component with its roles, `run_speed` and `acceleration` in the controller, scene version 9 with its migration, the Inspector with undo, `entity.get` and `entity.set`, the committed scenes written again. The character outside Play holds its idle.
  Read: engine/scene_io/src/component_serialization.cpp, engine/scene_io/src/scene_migration.cpp, engine/world/src/fields.cpp, editor/inspector_components.cpp, editor/entity_commands.cpp.
  Acceptance: A version 8 scene loads unchanged and its character moves as before. Model and clips survive undo, redo, duplicate, save, load, Play and Stop. An unknown clip name is kept and reported once. A malformed entry gives one warning.
  Validation: M with -L scene_io, -L world, -L simulation and -L editor, U, P.
  Evidence: M2 Pro, 2026-12-28, macos-debug: CTest `scene_io|world|simulation|editor|animation|assets` 1230/1230 on 978ba5a3, `editor` 802/802 again on b85ddc4f. The migration sets the running speed to the walking speed and the acceleration to 0, and no movement code changed. A character's clips survive undo, redo, duplicate, save, load, Play and Stop in one test. The eight committed scenes differ by the version and the two keys only.
  U on b85ddc4f, one editor session on a copy, shader validation on, no validation message: the mannequin holds `Idle_Loop`, and the image is byte-identical after redo, save and load, and Stop. "Moonwalk" gives one warning and stays in the file; a number as a clip gives one warning. The version 8 character course migrates and plays. No list clicked by hand: the Inspector test drives them.
  `golden compare` on 978ba5a3, fifteen cases passed: grass 143, grass_low 125 and particles_rain 3 pixels (KI-0029), the others identical. The two speeds have no effect before T005, and Play holds the idle until T006. CI refused 57681885: clang on Windows rejects an `Animator` that names only some clips. Its members now have initializers; the 22 changed sources compile with that warning in clang 20, the same CTest labels pass 1230/1230 again and `scripts/dev.sh tidy` passes. Not run: Windows and the sanitizers (CI).
  PR: https://github.com/etherhum/aurore-engine/pull/103

- [x] T005 — Walk, run and accelerate.
  Weight: heavy
  Host: any
  Depends on: T004
  Requirements: spec.md R2, R7, R10; D2, D3
  Scope: The action `run` from the keyboard, the gamepad and scenarios, on both platforms; the speed and acceleration of the character on the ground.
  Read: engine/platform/include/aurore/platform/input.hpp, engine/input/include/aurore/input/actions.hpp, engine/simulation/src/character_system.cpp, editor/scenario.cpp, editor/input_panel.cpp, ADR-0027, ADR-0028.
  Acceptance: The character walks, runs while the action is held and takes every speed between with a stick. It reaches its speed and stops within the set time, on slopes too. With an acceleration of 0 every present test of the controller passes unchanged.
  Validation: M with -L input, -L platform, -L simulation and -L editor, U, P.
  Evidence: M2 Pro, 2026-12-28, 4ce1c5ae, macos-debug: CTest `input|platform|simulation|editor|world` 1101/1101; the present controller tests are unchanged. On slopes of 0 to 40 degrees, in four directions, walking and running, the character reaches the speed it has without an acceleration, and stops, within speed / acceleration. Ten steps of 0.2 m cost it only its start. Without the new rule for the kept speed 38 assertions fail.
  U: one scenario in the editor on a copy, shader validation on, no message: at 2 and 6 m/s with 10 m/s^2 it walks 0.634 m in 19 ticks, stops from the run in 1.75 m, and the Input panel shows `run`. Shift and the east button were tested through SDL's events and a virtual pad, not by hand. No golden comparison: no committed scene and no drawing changed. Not run: Windows, clang-tidy and the sanitizers (CI); a real pad on Windows.
  PR: https://github.com/etherhum/aurore-engine/pull/104

- [x] T006 — Idle, walk and run by the real speed.
  Weight: heavy
  Host: any
  Depends on: T005
  Requirements: spec.md R2, R4, R6, R7
  Scope: The measured speed of a clip, blending, the shared phase, the state per tick and its display between two ticks, the connection to Play.
  Read: engine/simulation/include/aurore/simulation/display_poses.hpp, editor/play_session.hpp, editor/display_world.hpp, plan.md "Design".
  Acceptance: From rest to running and back the pose never jumps. A foot on the ground moves less than 2 cm during its step at walking and at running speed, measured on the committed clips, and less than 5 cm between them. Against a wall the legs stop. Two runs of the same input give the same poses. Pause and Step hold the exact tick. Stop restores the authored state.
  Validation: M with -L animation, -L simulation and -L editor, U in Play, P.
  Evidence: M2 Pro, 2026-12-28, 1dd217c8, macos-debug: CTest `animation|simulation|editor|assets|world` 1195/1195. On the committed clips (Walk_Loop 0.98 m/s, Jog_Fwd_Loop 5.89 m/s) a foot whose sole is down moves 1.0 cm at the walk, 0.5 cm at the run and at most 2.0 cm between; the roll over the toes, after the other heel has landed, is not counted. With a speed that changes at once a joint moves at most 14 cm per tick at the start and 15 cm at the stop, against 18 cm while running. The wall, equal runs, Pause, Step and Stop have tests.
  U: a scenario on a copy with Metal API and shader validation, no message: idle, walk, run, wall and Stop look right, and two runs gave three equal pictures out of three compared. No golden comparison: no committed scene has an Animator. CI refused e3ec6734: MSVC rejects the tick, a double, passed as a float. It is converted now, and `animation|simulation` passes 158/158 again. Not run: Windows, clang-tidy and the sanitizers (CI).
  For T008: between walk and run the blended feet sink up to 5 cm lower than at the walk; the model looks along +Z and a character walks along -Z, so its parts need a half-turn.
  PR: https://github.com/etherhum/aurore-engine/pull/105

- [x] T007 — Jump, fall and land.
  Weight: heavy
  Host: any
  Depends on: T006
  Requirements: spec.md R3, R7
  Scope: The rules for the air with their fades, the take-off in the jump clip.
  Read: engine/simulation/src/character_system.cpp, tests/test_character_course.cpp, plan.md "Design" (Air).
  Acceptance: A jump leaves the ground without a crouch, a long fall loops, and landing at rest and while running looks right. Steps, slopes and stairs of the course show no fall. A second jump at once works.
  Validation: M with -L animation, -L simulation and -L editor, U in Play, P.
  Evidence: M2 Pro, 2026-12-28, 0c85f147, macos-debug: CTest `animation|simulation|editor|assets|world` 1201/1202 on the same engine code; the one failure was a time limit in the new course test, corrected, then `animation|simulation` 169/169. On the committed clips: no crouch at the take-off (measured at import), the fall repeats, landings at rest and at the run, a second jump on each of the 14 ticks after a landing, and no joint that moves more than 27 cm in a tick (a run moves 18). At 1, 3 and 6 m/s the character is never in the air on the step, the 30 degree slope up and down, and the stairs; the ledge shows the fall.
  U: a scenario on a copy with Metal API and shader validation, no message: a jump at rest, a jump at the run with a second one at once, and a fall of 3 m look right. The course has no stairs: the test adds ten of 0.2 m. No golden comparison: no committed scene has an Animator. Not run: Windows, clang-tidy and the sanitizers (CI).
  PR: https://github.com/etherhum/aurore-engine/pull/106

- [x] T008 — Set the look, in both scenes.
  Weight: heavy
  Host: mac
  Depends on: T007
  Requirements: spec.md R2 to R9
  Scope: The character in `particle_scene.json` and `character_course.json` in place of the boxes, speeds and fades, golden cases with input at a fixed clock (idle, walk, run and jump) with their Mac references, frame times on the M2 Pro.
  Read: tests/test_particle_scene.cpp, tests/test_character_course.cpp, tools/aurore_cli/golden.cpp, tests/golden/suite.json, docs/performance/mac-frame-times.md.
  Acceptance: The human accepts idle, walk, run, jump, landing, feet and shadow in motion, and the references, with those of `particle_scene.json` that change. The human sees the frame times with and without the character.
  Validation: M, MG with the new cases, U watched by the human, P.
  Evidence: M2 Pro, 2026-12-28, e320da73, macos-debug: CTest `animation|simulation|physics|editor|world` 1130/1130 and the golden tool's tests. The mannequin walks at 1.6 m/s and runs at 5.5 m/s. Found and fixed: a character at rest slid down a slope by about 5 cm/s, which also drew the map from above in every frame; a test holds it. The maintainer watched both scenes in a Release editor and accepted the look, the four references and the frame times.
  MG: all 19 cases pass, also with Metal shader validation and without a message. No reference of `particle_scene.json` changed: its views do not show the player. The four new cases gave the same pixels in repeated runs. The 15 others ran before the slope fix, which only acts in Play; the four new ones ran after it.
  Frame times at 1920x1080, High, with and without the character: forest 15.9 and 15.7 ms at rest, 16.5 and 15.9 ms in motion; course 3.1 and 2.8 ms (mac-frame-times.md). Not run: Vulkan on Windows (T009), clang-tidy and the sanitizers (CI).
  PR: https://github.com/etherhum/aurore-engine/pull/107

- [x] T009 — Prove it on Windows.
  Weight: heavy
  Host: windows
  Depends on: T008
  Requirements: spec.md R5, R7, R9, R10
  Scope: The GPU suite, the Windows references of the new and changed cases, the FLIP comparison with the Mac, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json.
  Acceptance: The cases without the character change no pixel. The others stay under the FLIP limit and the human accepts them. Vulkan validation is clean.
  Validation: G, P.
  Evidence: 2026-12-28, `16dc3d73`, RX 7900 XTX, Windows 11, msvc-debug: the fifteen earlier cases change no pixel. The four new ones repeat every byte; worst FLIP tile against the Mac set: idle 0.059, jump 0.028, walk 0.027, run 0.221. The maintainer saw them beside the Mac ones: "Accept all four". The hidden [gpu] cases (46, 2 and 2) and the 16 `[cli]` cases pass, clang-format is clean, and no log has a Vulkan validation message. The first runs had four cases at a time, each in its own editor.
  `character_run` misses the limit because Jolt puts the character about 1 mm aside on uneven ground; with the start moved by 1.3 mm the tile is 0.063. The maintainer chose "Accept the drift" over Jolt's cross-platform mode and over another scene: KI-0032, and `hosts_differ` in suite.json. Live, on a copy: a clip preview, an edit of the Animator with undo and redo, save and load, Play and Stop gave the expected images.
  Times at High with and without the character: forest 3.17 and 3.16 ms at rest, 3.16 and 3.12 in motion, course 0.264 and 0.260 (research.md). Not run: `hosts_differ` on a Mac GPU (T010; its test runs in CI), clang-tidy and the sanitizers (CI).
  PR: https://github.com/etherhum/aurore-engine/pull/108

- [x] T010 — Converge M51.
  Weight: heavy
  Host: any
  Depends on: T009
  Requirements: spec.md R1 to R10
  Scope: The code against spec, plan and ADR, the full suites of both hosts, the code map, KI-0011, the notes for the next milestones, the human demo.
  Read: plan.md, AGENTS.md sections 3 and 3bis.
  Acceptance: Every requirement has its evidence or a recorded limit. The daily full matrix passed on the converging code. The demo is stated and runs.
  Validation: M, MG, P, a full CI run.
  Evidence: 2026-12-28, `03c64a02`, M2 Pro: R1 to R10 have evidence in T001 to T010; the review, the limits and the notes for the next milestones are in plan.md "Convergence (T010)". No code changed since T009, which proved Windows. KI-0011 matches the importer. ADR-0019, ADR-0031, the architecture map and the text of the demo were corrected.
  macos-debug: CTest 1744/1745; the golden image check then passed, once `git lfs pull` had fetched the new images. The hidden [gpu] cases pass with API and shader validation (46, 16 and 2). `golden compare`, nineteen cases: foliage 2, grass 144, grass_low 125 and particles_rain 3 pixels (KI-0029), the others identical; worst FLIP tile 0.064; `character_run` 0.221 is reported and does not decide (KI-0032); also with shader validation. Every log has validation on and only the known import warnings.
  Demo in macos-release: its command, Play and Stop through the CLI, and two scenarios with input: idle, walk, run, jump, 40 s to the storm, Stop; the fall from the ledge of the course. The storm with and without rain differs on the body: shinier and 4% darker. The human accepted the look in T008 and T009. The full matrix runs on the final head and is linked in the PR. Not run: keys by hand.
  PR: https://github.com/etherhum/aurore-engine/pull/109
