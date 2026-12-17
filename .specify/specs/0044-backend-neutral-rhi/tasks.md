# Tasks: 0044 - Backend-neutral RHI

Milestone: M43
Feature-ID: F4401
Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md); evidence lines stay under 800 characters.
- **Order:** T001, T002, T003, T004, T005, T006, T007, T008, T009.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; spec.md; the selected task; ADR-0043; [research.md](research.md) for the touched finding; `docs/architecture/code-map.md` (Vulkan backend and renderer slices).
- **Gates:** none beyond the decision batch ([0043 spec](../0043-architecture-layering/spec.md#execution-rule)). Golden references are never updated without the human.

## Atomic tasks

- [ ] T001 — Report device capabilities and make CPU-visible uploads safe.
  Weight: light
  Depends on: 0043:T008
  Requirements: spec.md R1, R2; ADR-0043 Decisions 1, 6.
  Scope: `rhi::DeviceCapabilities`, `Device::capabilities()`, `frames_in_flight()`, `memory_budget()`; the compute alignment from the device limit; `CpuToGpu` bounds check and flush; `SceneRenderer::kInstanceSlots` tied to `frames_in_flight()`; capabilities in the log and the editor's session probe; fakes updated.
  Read: common read set; research.md RHI-7, RHI-11, RHI-12 rows; `rhi/device.hpp`; `vulkan_device_selection.cpp`; `vulkan_resources.cpp` (ranges).
  Acceptance: capabilities reported; an out-of-range upload fails with an error; no caller uses a private frames-in-flight constant.
  Validation: V-CPU `-L rhi -L scene_renderer`; V-LIVE; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T002 — Size push constants per pipeline and survive a failed frame.
  Weight: light
  Depends on: T001
  Requirements: spec.md R3; ADR-0043 Decisions 2, 7.
  Scope: `GraphicsPipelineDesc::push_constant_size` checked against capabilities; the renderer states its sizes; the `render_frame` guard; a typed device-lost error; KI-0004's backend table and KI-0018 items updated.
  Read: common read set; research.md RHI-4, RHI-9 rows; `vulkan_pipeline.cpp` (ranges); `vulkan_device.cpp` frame loop.
  Acceptance: a test throws inside the record callback and the next frame completes; the fixed 128 B graphics range is gone.
  Validation: V-CPU `-L rhi -L scene_renderer`; a GPU test; V-LIVE; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T003 — Load shaders as backend blobs by name and probe Metal output.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R4; ADR-0043 Decision 4.
  Scope: `rhi::ShaderBlob`; build manifest from `AuroreShaders.cmake`; `shader_system::ShaderLibrary`; renderer, environment builder, samples and tests stop naming `.spv`; compiler and hot reload take the target from the device; one `ShaderStage` enum; the Metal-source probe with an expected-failure list recorded in this folder.
  Read: common read set; research.md RHI-3, RND-2 rows and "Slang and Metal"; `engine/shader_system`; `cmake/AuroreShaders.cmake`; `rhi/pipeline.hpp`.
  Acceptance: no `.spv` literal outside `shader_system` and the build; SPIR-V bytes unchanged; the probe result recorded; hot reload still works.
  Validation: V-CPU `-L shader_system -L scene_renderer`; V-LIVE hot reload; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T004 — Generate the C++ side of GPU layouts from Slang.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R5; ADR-0043 Decision 3.
  Scope: shared Slang layout modules; a reflection-to-C++ generator in the build; generated headers replacing `MaterialParams`, `EnvironmentParams`, `AtmosphereParams`, `FogParams`, `LightData`, `ShadowCascadeData`, `TerrainParams`, `VegetationParams`, the 15 push-constant structs and the cluster and cap constants; duplicate shader definitions replaced by imports; code-map contract traps updated.
  Read: common read set; research.md RHI-15, RND-3 rows; `scene_renderer.cpp:27-220`; the reflection-offset tests; KI-0004, KI-0017.
  Acceptance: one definition per layout (grep); changing a Slang field without regenerating fails the build; behavior unchanged.
  Validation: V-CPU `-L shader_system -L lighting -L scene_renderer`; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T005 — Route every upload, compute job and readback through one upload service.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R6; ADR-0043 Decisions 6, 8.
  Scope: `UploadService` (staging ring, batched frame-start copies, timeline semaphore, in-place path for host-visible device-local memory); the three upload paths, compute jobs and readback share one submit helper; timeline semaphores enabled.
  Read: common read set; research.md RHI-8 row and "Uploads and memory budget"; `vulkan_resources.cpp` (ranges); `vulkan_compute_job.cpp`; `vulkan_device.cpp:608-655`.
  Acceptance: no per-call command pool or fence remains in `vulkan_resources.cpp`; texture import, previews and capture still work; synchronization validation clean.
  Validation: V-CPU `-L rhi -L assets`; V-LIVE import, preview and capture with synchronization validation; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T006 — Add parameter blocks and a bindless table, and move compute jobs onto them.
  Weight: heavy
  Depends on: T002, T004
  Requirements: spec.md R7; ADR-0043 Decision 2.
  Scope: parameter-block layouts and groups from reflection; `CommandList::bind_group`; the bindless table as an RHI object with membership tracking and a capability-bounded variable count; environment build, atmosphere and volume-demo compute jobs migrate (a mip chain in one job); the fixed compute slots (set 1) deleted; fakes implement the new calls.
  Read: common read set; research.md RHI-2, RHI-10, RHI-13 rows and "Slang's binding guidance"; `rhi/descriptor.hpp` (ranges); `vulkan_descriptors.cpp` (ranges); the T003 probe report.
  Acceptance: set 1 gone; the environment build's dispatch count drops; the atmosphere CPU-versus-GPU comparison passes.
  Validation: V-CPU `-L rhi -L scene_renderer`; `samples/atmosphere_check`; V-LIVE; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T007 — Move lights, shadows, environment and atmosphere into a renderer-owned frame block.
  Weight: heavy
  Depends on: T005, T006
  Requirements: spec.md R8; ADR-0043 Decision 5.
  Scope: lights, clusters, cascades, the shadow map, environment and atmosphere become renderer-owned resources in a frame/view parameter block; the matching `Device` calls, binding-state classes and "dirty then wait for all fences" blocks deleted.
  Read: common read set; research.md RHI-1 row; `rhi/device.hpp:131-303`; `vulkan_descriptors.hpp:152-300`; `scene_renderer.cpp` lighting and shadow ranges.
  Acceptance: those calls are gone from `Device`; the noon, sunset, courtyard and cluster cases unchanged; dragging the sun works.
  Validation: V-CPU `-L rhi -L lighting -L shadows -L scene_renderer`; V-LIVE sun drag; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T008 — Move the remaining features and delete the global descriptor set.
  Weight: heavy
  Depends on: T007
  Requirements: spec.md R8; ADR-0043 Decision 5.
  Scope: fog, terrain, vegetation, grass, materials and pass inputs move; the 19-binding set, its constants and the descriptors constructor go; shaders carry no `vk::binding`; the descriptor code becomes table-driven.
  Read: common read set; research.md RHI-1, RHI-2, RHI-14 rows; `rhi/descriptor.hpp`; `vulkan_descriptors.cpp`; fog, terrain and vegetation ranges of `scene_renderer.cpp`.
  Acceptance: `grep vk::binding shaders` is empty; `Device` names no renderer feature; descriptor code under about 300 lines.
  Validation: V-CPU `-L rhi -L scene_renderer -L editor`; V-LIVE terrain and vegetation scenes; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T009 — Converge M43 and give the human demo.
  Weight: heavy
  Depends on: T001, T002, T003, T004, T005, T006, T007, T008
  Requirements: spec.md R1-R9; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; full local suite and full golden suite; the Metal probe report; KI-0004, KI-0017, KI-0018, code map and architecture overview updated; a full-matrix CI run on the converging head.
  Read: common read set; plan.md "Human demo".
  Acceptance: every requirement has evidence; the [demo](plan.md#human-demo) runs.
  Validation: V-CPU full; V-GOLDEN all cases; V-LIVE the demo; full-matrix CI.
  Evidence:
  PR:
