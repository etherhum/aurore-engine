# Tasks: 0052 - Volumetric clouds

Milestone: M36
Feature-ID: F5201
Status: DRAFT

## Shared task contract

- Read: the [spec and decisions](spec.md), [plan](plan.md), [research](research.md) and [ADR-0055](../../../docs/decisions/ADR-0055-volumetric-clouds.md) apply throughout.
- M, MG, U, G and P refer to [validation](plan.md#validation). Keep each evidence line under 800 characters.

## Atomic tasks

- [ ] T001 — Add a repeating sampler and 8-bit 3D images to the RHI.
  Weight: light
  Host: mac
  Depends on: none
  Requirements: spec.md R9; D7
  Scope: `StaticSampler::LinearRepeat` and `R8G8B8A8_UNORM` in `create_sampled_image`, on Vulkan, Metal and the fakes. Other formats stay refused.
  Read: engine/rhi/include/aurore/rhi/bind_group.hpp, engine/rhi/include/aurore/rhi/descriptor.hpp, engine/rhi/vulkan/src/vulkan_resources.cpp, engine/rhi/metal/src/metal_bind_groups.cpp, tests/gpu_bench.hpp.
  Acceptance: A conformance case writes an 8-bit 3D image in a compute pass and reads it across its border with the repeating sampler. Sizes in bytes follow the format.
  Validation: M with -L rhi and the GPU suite on the Mac with Metal validation; Windows in T008; P.
  Evidence: pending
  PR: pending

- [ ] T002 — Save clouds in the scene and edit them.
  Weight: heavy
  Host: any
  Depends on: T001
  Requirements: spec.md R7; D5, D6
  Scope: `world::CloudSettings` with its fields, scene version 7 with its migration, the "Clouds" section with undo, Play and Stop, the committed scenes written again at version 7. Nothing is drawn yet.
  Read: engine/world/include/aurore/world/fog_settings.hpp, engine/scene_io/src/fog_settings.cpp, engine/scene_io/src/scene_migration.cpp, editor/fog_authoring.hpp, editor/sky_panel.cpp, engine/world/include/aurore/world/fields.hpp.
  Acceptance: A version 6 scene loads without clouds and unchanged. Clouds survive save, load, undo, Play and Stop. A malformed entry gives one warning and no clouds.
  Validation: M with -L scene_io and -L editor, P.
  Evidence: pending
  PR: pending

- [ ] T003 — Draw the clouds.
  Weight: heavy
  Host: mac
  Depends on: T002
  Requirements: spec.md R1, R2, R3, R9; D1
  Scope: `CloudFeature`: the noises, the density and its C++ twin, the march at reduced resolution with its light, the drawing in the post pass before the fog, the drift with the wind. No history, shadows or sky light.
  Read: engine/scene_renderer/src/features/fog_feature.cpp, engine/scene_renderer/src/scene_renderer.cpp (begin_frame, add_passes), shaders/post_process.frag.slang, shaders/atmosphere_common.slang, shaders/frame_block.slang.
  Acceptance: Clouds show from below, inside and above, at noon and at sunset, behind terrain and in front of the sun's disc. The shader and its C++ twin give the same density. The nine present cases change no pixel. Clean API validation.
  Validation: M with -L scene_renderer and -L lighting, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T004 — Complete the image over several frames.
  Weight: heavy
  Host: mac
  Depends on: T003
  Requirements: spec.md R3, R4, R8; D2
  Scope: The march at quarter resolution, the history with its movement and rejection, enlargement by depth, the `clouds` group of the quality profile.
  Read: engine/scene_renderer/src/features/fog_feature.cpp (history), engine/scene_renderer/include/aurore/scene_renderer/quality.hpp, plan.md "Design".
  Acceptance: A camera at rest settles to a still image. A fast turn, a move behind a ridge and a cut leave no visible trail. Two runs of a scenario give the same image. The time of each pass is recorded once per quality level.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T005 — Let the clouds shade the ground and the fog.
  Weight: heavy
  Host: mac
  Depends on: T004
  Requirements: spec.md R5, R9; D3
  Scope: The shadow map of the clouds and its use for the sun in the lit surfaces, terrain, plants, grass and fog.
  Read: shaders/lit_common.slang, shaders/terrain.frag.slang, shaders/fog_inject.comp.slang, shaders/post_process.frag.slang (apply_fog).
  Acceptance: Shadows lie under their clouds for a high and a low sun, move with them and do not swim when the camera moves. Fog shows shafts between clouds. Without clouds no pixel changes.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T006 — Light the scene with the cloudy sky.
  Weight: heavy
  Host: mac
  Depends on: T005
  Requirements: spec.md R6; D4
  Scope: Clouds in the source cube of the sky's environment, and its repeated rebuild in slices while they move.
  Read: engine/scene_renderer/src/features/sky_environment_feature.cpp, shaders/atmosphere_sky_cube.comp.slang, ADR-0033 section 4.
  Acceptance: A covered sky darkens and greys ambient light and reflections. No jump shows while clouds pass. The added time per frame is recorded.
  Validation: M with -L scene_renderer, MG, U, P.
  Evidence: pending
  PR: pending

- [ ] T007 — Set the look and the time, with a cloud scene.
  Weight: heavy
  Host: mac
  Depends on: T006
  Requirements: spec.md R1, R2, R4, R8; D8
  Scope: The generated `cloud_scene.json` (the terrain under clouds), defaults and quality levels, two golden cases (noon and sunset) with their Mac references, frame times on the M2 Pro.
  Read: tests/golden/suite.json, docs/performance/mac-frame-times.md, tests that generate terrain_scene.json.
  Acceptance: The goal of D8 is met in Release. The human accepts the clouds in motion and the two references.
  Validation: M, MG with the new cases, U watched by the human, P.
  Evidence: pending
  PR: pending

- [ ] T008 — Prove the clouds on Windows.
  Weight: heavy
  Host: windows
  Depends on: T007
  Requirements: spec.md R8, R9
  Scope: The GPU suite with T001's case, the Windows references of the two new cases, the FLIP comparison with the Mac, frame times on the RX 7900 XTX, fixes.
  Read: ADR-0052, tests/golden/suite.json.
  Acceptance: The nine present cases change no pixel. The new ones stay under the FLIP limit and the human accepts them. Vulkan validation is clean.
  Validation: G, P.
  Evidence: pending
  PR: pending

- [ ] T009 — Converge M36.
  Weight: light
  Host: any
  Depends on: T008
  Requirements: spec.md R1 to R9
  Scope: Code against spec, plan, tasks and ADR-0055; the full CI matrix; the catalog, the roadmap and the demo.
  Read: plan.md, ADR-0055, constitution section 6.
  Acceptance: No missing requirement or unapproved difference. The full matrix passes on the converging head. The human demo is stated.
  Validation: P and a dispatched full CI run.
  Evidence: pending
  PR: pending
