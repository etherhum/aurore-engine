# Tasks: 0056 - Glow and fire

Milestone: M53
Feature-ID: F5601
Status: APPROVED

## Shared task contract

- Read: the [spec](spec.md), [plan](plan.md), [decisions](../0055-time-of-day/spec.md#decisions), [research](../0055-time-of-day/research.md) and [ADR-0060](../../../docs/decisions/ADR-0060-glow-and-fire.md) apply throughout.
- M, MG, U, G and P refer to [validation](../0055-time-of-day/plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [ ] T001 — Let materials glow.
  Weight: heavy
  Host: any
  Depends on: 0055:T007
  Requirements: spec.md R1, R2, R10; D4
  Scope: The glow in the material record, material format 2, the lit shader, the Material section with undo, thumbnails and previews.
  Read: shaders/layouts/material.slang, engine/assets/include/aurore/assets/material_asset.hpp, shaders/lit_common.slang (shade_material), editor/material_authoring.hpp, tests/test_material_asset.cpp, tests/test_gpu_layouts.cpp, ADR-0021.
  Acceptance: A glowing surface keeps its brightness without any light and dims with the exposure and in fog. A texture limits the glow to a part. Save and load keep the values, and a broken value is reported with its cause. Version 1 files load unchanged. The golden cases change no pixel.
  Validation: M with -L assets, -L materials, -L gpu_layouts and -L editor, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T002 — Give bright places a halo.
  Weight: heavy
  Host: mac
  Depends on: T001
  Requirements: spec.md R3, R6, R10; D4
  Scope: `BloomFeature`, its strength in the scene's settings and in scene version 12, the limit for single pixels, its cost at each quality level.
  Read: engine/scene_renderer/src/features/post_feature.cpp, shaders/post_process.frag.slang, engine/scene_renderer/src/quality.cpp, engine/scene_io/include/aurore/scene_io/scene_migration.hpp, ADR-0034 section 2.
  Acceptance: A lantern and the sun's disc have a soft halo at every size of the view. A small bright thing does not flicker while the camera moves. The automatic exposure stays steady with it. Strength 0 adds no pass and changes no pixel.
  Validation: M with -L scene_renderer and -L scene_io, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T003 — Light a fire.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R4, R5, R6, R7, R10; D4
  Scope: The `Fire` component with its fields, its place in scene version 12, a Create entry and command, flames, embers, smoke, the flicker of the light beside it, wind and rain.
  Read: engine/world/src/fields.cpp, engine/scene_renderer/src/features/particle_feature.cpp, shaders/particles.comp.slang, shaders/particle_motion.slang, editor/light_feed.cpp, editor/menu_bar.cpp, tests/test_particles.cpp, ADR-0056.
  Acceptance: A fire is created, moved, edited, saved and loaded, with undo. Flames and embers bend with the wind, stand behind a stone and fade in fog. The light flickers and its authored value stays. In a storm the fire is lower. Two runs give the same pixels. A scene without a fire has no new pass.
  Validation: M with -L world, -L scene_io, -L scene_renderer and -L editor, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T004 — Build the camp at night and set the look.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R8, R9; D4, D5
  Scope: `stone_fire_pit` and `wooden_lantern_01` with their materials and licence records, `camp_scene.json`, golden cases for the fire and a lantern, the final working values, frame times on the M2 Pro, the human's look.
  Read: projects/Sandbox/Assets/README.md (Props), tests/test_starter_scene.cpp, tests/golden/suite.json, docs/performance/mac-frame-times.md (Method), plan.md "Human demo".
  Acceptance: Each file's MD5 matches the Poly Haven API. The human accepts the scene in motion and the references, and sees the frame times. Two runs give the same pixels. The demo runs as written.
  Validation: M with -L editor, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T005 — Prove it on Windows.
  Weight: heavy
  Host: windows
  Depends on: T004
  Requirements: spec.md R1 to R10
  Scope: The GPU suite, the Windows references of the new cases, the FLIP comparison with the Mac, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json.
  Acceptance: The earlier cases change no pixel. The new ones stay under the FLIP limit and the human accepts them. Vulkan validation is clean.
  Validation: G, P.
  Evidence: pending
  PR: pending

- [ ] T006 — Converge M53.
  Weight: heavy
  Host: any
  Depends on: T005
  Requirements: spec.md R1 to R10
  Scope: The code against spec, plan and ADR, the full suites of both hosts, the architecture map, the notes for M25, the human demo.
  Read: plan.md, AGENTS.md sections 3 and 3bis.
  Acceptance: Every requirement has its evidence or a recorded limit. The full CI matrix passed on the converging code. The demo is stated and runs.
  Validation: M, MG, P, a full CI run.
  Evidence: pending
  PR: pending
