# Tasks: 0027 - The nature reference scene

Milestone: M25
Feature-ID: F2701, F2702
Status: APPROVED

## Shared task contract

- Read: the [spec](spec.md), [plan](plan.md), [decisions](../0055-time-of-day/spec.md#decisions), [research](../0055-time-of-day/research.md) and [ADR-0061](../../../docs/decisions/ADR-0061-nature-reference-scene.md) apply throughout.
- M, MG, U, G and P refer to [validation](../0055-time-of-day/plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [ ] T001 — Collide with a model's own shape.
  Weight: heavy
  Host: any
  Depends on: 0056:T006
  Requirements: spec.md R2, R3, R9; D6
  Scope: The mesh shape in the physics types, the backend interface and Jolt, its triangles from the imported mesh with the entity's scale, the static-only rule, the Collider section, the outline, scene version 13, the character and the camera against it.
  Read: engine/physics/types/include/aurore/physics/types.hpp, engine/physics/include/aurore/physics/physics_backend.hpp, engine/physics/jolt/src/jolt_physics_backend.cpp, engine/world/include/aurore/world/physics_eligibility.hpp, editor/physics_authoring.hpp, editor/collider_outline.hpp, tests/test_physics_backend.cpp, ADR-0025.
  Acceptance: The character stands on a turned and scaled model where it is drawn, slides along it and does not fall through at a run or from a height. The camera does not enter it. A body that moves is refused with its cause. Create, undo, save, load, Play and Stop work. Scenes of version 12 load unchanged.
  Validation: M with -L physics, -L world, -L scene_io, -L simulation and -L editor, U, P.
  Evidence: pending
  PR: pending

- [ ] T002 — Make forests cheaper to draw.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R5, R9; D7
  Scope: One measurement of where a frame of `particle_scene` and `foliage` spends its time, then the smallest change that it supports.
  Read: docs/performance/mac-frame-times.md, engine/scene_renderer/src/vegetation_logic.cpp, engine/scene_renderer/src/features/vegetation_feature.cpp, engine/scene_renderer/src/features/scene_opaque_feature.cpp, shaders/vegetation_cull.comp.slang, shaders/textured_mesh.frag.slang, ADR-0053, KI-0029.
  Acceptance: `particle_scene` in the storm at High takes at most 14 ms on the M2 Pro (20.9 before), or the report says what is left and what it would take. The golden cases change no pixel beyond KI-0029, or the human sees and accepts the change.
  Validation: M with -L scene_renderer and -L gpu_layouts, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T003 — Bring in the rocks, trunks and tall firs.
  Weight: heavy
  Host: any
  Depends on: T002
  Requirements: spec.md R7; D5
  Scope: The twelve models of the approved list that 0056 did not bring, their project materials, sidecars and licence records, the merged transparency image of the firs, their simplified versions.
  Read: projects/Sandbox/Assets/README.md (Props, Vegetation), tests/test_vegetation_scene.cpp (the RGBA generator), research.md "Content" of 0055.
  Acceptance: Each file's MD5 matches the Poly Haven API, and no file has more than 100 MB. Every model shows in the asset browser with its material and can be placed. The firs sway, cast shadows and have their versions. Nothing outside the approved list is downloaded.
  Validation: M with -L assets and -L editor, U, P.
  Evidence: pending
  PR: pending

- [ ] T004 — Build the valley.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R1, R2, R5; D3, D8
  Scope: `nature_scene.json` with its generator: terrain, path, forest, rocks, trunks, camp, viewpoint, hollow, colliders and the character, at noon in fair weather. A test walks the path on the real physics backend.
  Read: tests/test_particle_scene.cpp, tests/test_starter_scene.cpp, tests/sandbox_character.hpp, engine/world/include/aurore/world/terrain.hpp, engine/world/include/aurore/world/vegetation.hpp.
  Acceptance: The generator rebuilds every file byte for byte. The test walks the whole path. No rock or tree floats, and no plant stands on the path. The human sees four views, before the light is set. The time at each view is recorded.
  Validation: M with -L editor and -L physics, U, P.
  Evidence: pending
  PR: pending

- [ ] T005 — Set day, night and storm.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R4, R5, R8; D3, D7
  Scope: Clock, weather sequence, fog, exposure, lanterns, fire and halo, the final working values, three golden cases, the times along the path, the human's walk.
  Read: tests/golden/suite.json, docs/performance/mac-frame-times.md (Method), plan.md "Human demo".
  Acceptance: The human walks the path through a day, a night and a storm and accepts the scene and its references. No point on the path takes more than 16.7 ms at 1920x1080 and High. Two runs give the same pixels, within KI-0029.
  Validation: M with -L editor, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T006 — Prove that the scene survives editing.
  Weight: light
  Host: any
  Depends on: T005
  Requirements: spec.md R6; F2702
  Scope: One editor session on a copy of the Sandbox: import a model, place it, give it a material and a collider, move a lantern, change the hour, save, exit, start again and reload. Fixes for what it finds.
  Read: .agents/procedures/live-editor-check.md, editor/automation_commands.hpp.
  Acceptance: After the restart the saved file loads with every reference, the view equals the one before the exit, and the logs have no warning beyond the known import ones.
  Validation: U, P.
  Evidence: pending
  PR: pending

- [ ] T007 — Prove it on Windows.
  Weight: heavy
  Host: windows
  Depends on: T006
  Requirements: spec.md R2 to R9
  Scope: The GPU suite, the Windows references of the new cases, the FLIP comparison with the Mac, the walk along the path, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json, KI-0032.
  Acceptance: The earlier cases change no pixel, except those accepted in T002. The new ones stay under the FLIP limit and the human accepts them. The path can be walked. Vulkan validation is clean.
  Validation: G, P.
  Evidence: pending
  PR: pending

- [ ] T008 — Converge M25.
  Weight: heavy
  Host: any
  Depends on: T007
  Requirements: spec.md R1 to R9
  Scope: The code against spec, plan and ADR, the full suites of both hosts, the architecture map, README pictures of the scene, what the scene showed to be missing, the human demo.
  Read: plan.md, AGENTS.md sections 3 and 3bis.
  Acceptance: Every requirement has its evidence or a recorded limit. The full CI matrix passed on the converging code. The demo is stated and runs. The nature and atmosphere block of ADR-0032 is closed.
  Validation: M, MG, P, a full CI run.
  Evidence: pending
  PR: pending
