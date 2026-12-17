# Tasks: 0045 - One graph-built frame pipeline

Milestone: M44
Feature-ID: F4501
Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md); evidence lines stay under 800 characters.
- **Order:** T001, T002, T003, T004, T005, T005a, T005b, T006, T007, T008, T009. T006 may follow T003 directly; T008 may follow T004.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; spec.md; the selected task; ADR-0044; ADR-0006; [research.md](research.md) for the touched finding; `docs/architecture/code-map.md` (renderer slice).
- **Gates:** none beyond the decision batch ([0043 spec](../0043-architecture-layering/spec.md#execution-rule)). Golden references are never updated without the human.

## Atomic tasks

- [ ] T001 — Extend the render graph to buffers, compute, transients and attachment load/store.
  Weight: heavy
  Depends on: 0044:T009
  Requirements: spec.md R1; ADR-0044 Decision 1 (amends ADR-0006).
  Scope: `engine/render_graph` (typed image and buffer resources, pooled transients, imports and exports with final states, raster/compute/copy passes, full usages, subresource ranges, pass culling, cycle assert, per-pass label and timestamp); `OffscreenRenderingDesc` load/store/discard in the RHI and Vulkan backend; batched Synchronization2 barriers; a shared clear constant; ADR-0006 amendment line.
  Read: common read set; research.md RND-1, RHI-5, RND-12 rows and "Metal lowering"; `engine/render_graph/*`; `rhi/sync.hpp`; `rhi/command_list.hpp`; KI-0003.
  Acceptance: CPU tests on the counting device cover transients, exports, ranges, culling, cycles and derived store ops; `lighting_demo` output unchanged.
  Validation: V-CPU `-L render_graph -L rhi`; clang-asan run of the graph tests; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T002 — Build each view's whole frame as one graph and import it in the viewport.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2; ADR-0044 Decision 2.
  Scope: `SceneRenderer::add_passes(graph, view)` with unmigrated features as opaque passes; the editor viewport, asset previews and `lighting_demo` build and execute the graph; colour and id images exported for ImGui and picking; `record_prepasses`/`record_scene`/`draw_post` deleted; no manual transition left in `viewport_panel.cpp` or `asset_preview.cpp`; KI-0003's viewport part closed.
  Read: common read set; research.md RND-1 and KI-0003 rows; `editor/viewport_panel.cpp:428-482`; `editor/asset_preview.cpp:356-371`; `samples/lighting_demo/main.cpp:458-554`; `scene_renderer.hpp:305-308`.
  Acceptance: one code path; previews, picking and resize work; goldens unchanged.
  Validation: V-CPU `-L scene_renderer -L editor`; V-LIVE Lit, Unlit, previews, resize, picking; GPU timings before and after; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T003 — Split shadows, light culling, scene and post into feature modules.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3; ADR-0044 Decision 3.
  Scope: the module interface (`prepare`, `add_passes`, `FrameTextures`); `ShadowFeature`, `LightCullingFeature`, `SceneOpaqueFeature`, `PostFeature` under `engine/scene_renderer/src/features/`; their manual barriers removed; tests per module on the fake device.
  Read: common read set; research.md RND-7 row; `scene_renderer.cpp` shadow (1596-1700), light-culling (2056-2082) and scene/post (2267-2414) ranges.
  Acceptance: no manual barrier in these modules; goldens unchanged.
  Validation: V-CPU `-L scene_renderer`; V-LIVE; timings; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T004 — Split atmosphere and fog into feature modules.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R3; ADR-0044 Decision 3.
  Scope: `AtmosphereFeature` (lookups, sky view, aerial perspective) and `FogFeature` (injection, history, integration) owning persistent resources imported per frame; the hand-tracked states removed.
  Read: common read set; research.md RHI-5 row (state fields); `scene_renderer.cpp` atmosphere (1285-1575) and fog (1181-1284, 2083-2186) ranges.
  Acceptance: fog history behaves as before; sky, fog and fog-heatmap cases unchanged.
  Validation: V-CPU `-L scene_renderer`; V-LIVE `fog_scene` and `sky_scene`; timings; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T005 — Split terrain, vegetation and grass into modules and remove the last manual barriers.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R3; ADR-0044 Decisions 2-3.
  Scope: `TerrainFeature`, `VegetationFeature`, `GrassFeature` with buffer usages for indirect arguments and instance streams; `SceneRenderer` reduced to orchestration; `volume_demo` and `atmosphere_check` moved to the graph or given a documented exemption; a check that no `transition_image` or `memory_barrier` call remains in `engine/scene_renderer` (except the environment builder until T008) or `editor/`.
  Read: common read set; research.md RHI-5 and RND-7 rows; `scene_renderer.cpp` vegetation and grass (1702-2055) ranges.
  Acceptance: the check passes; grass, foliage, vegetation and terrain cases unchanged.
  Validation: V-CPU `-L scene_renderer`; V-LIVE; timings; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T005a — Alias transient memory between passes with disjoint lifetimes.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R3a; ADR-0044 Decision 1.
  Scope: lifetime intervals per transient; placement into shared VMA memory blocks; aliasing barriers and an initial discard or clear for every aliased resource; a pooling-only switch and a clobber switch; transient memory reported per frame.
  Read: common read set; research.md "Unreal RDG", "SEED Halcyon" and "Vulkan practice"; `engine/render_graph/*`; VMA aliasing in `rhi/vulkan/src`.
  Acceptance: CPU tests on the counting device cover placement and aliasing barriers; the goldens pass with aliasing on, off and with clobbering; transient memory and pass timings before and after recorded.
  Validation: V-CPU `-L render_graph -L rhi`; V-GOLDEN three ways; V-LIVE with synchronization validation; V-CI.
  Evidence:
  PR:

- [ ] T005b — Run eligible compute passes on an async compute queue.
  Weight: heavy
  Depends on: T005a
  Requirements: spec.md R3b; ADR-0044 Decision 1.
  Scope: a second queue in the RHI when capabilities report one (fakes and capabilities updated); cross-queue waits through timeline semaphores; `AsyncCompute` scheduling with fences at producer and consumer boundaries and ownership transfers or concurrent sharing per resource; graphics-queue fallback and a switch; candidate passes marked async only where timings improve.
  Read: common read set; research.md "Unreal RDG" (async compute fences); `vulkan_device_selection.cpp` queue families; the M43 upload service's timeline semaphore.
  Acceptance: the goldens pass with async on and off; synchronization validation clean; the per-pass timing table shows the gain for each async pass (passes with no gain stay on the graphics queue).
  Validation: V-CPU `-L render_graph -L rhi -L scene_renderer`; V-GOLDEN both ways; V-LIVE with synchronization validation and timings; V-CI.
  Evidence:
  PR:

- [ ] T006 — Cull meshes against the view and each shadow cascade on the CPU.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R4; ADR-0044 Decision 5.
  Scope: local bounds computed at mesh upload and carried into `Draw`; main-view and per-cascade culling with `box_outside_view`; `FrameStats` counters for submitted and culled draws.
  Read: common read set; research.md RND-5 row; `scene_logic.hpp:70-94,453`; `record_shadow_cascade`.
  Acceptance: tests for kept and culled boxes, including cascades without depth planes; draw counts drop on `starter_scene`; goldens unchanged.
  Validation: V-CPU `-L scene_renderer`; GPU timings before and after for the scene and shadow passes; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T007 — Add quality profiles with a capability-chosen default and a runtime switch.
  Weight: heavy
  Depends on: T005, 0044:T001
  Requirements: spec.md R5; ADR-0044 Decision 4.
  Scope: `QualityProfile` (shadows, fog, sky, terrain, vegetation and grass groups; Low, Medium, High, Ultra; High = today); default from `capabilities()` and the memory budget; switch at a frame boundary with fallback to the previous profile; per-machine user settings; an editor menu and an automation command; golden runs pin High; fog memory per profile reported.
  Read: common read set; research.md RND-4 row and "Quality and scalability"; `cascade_data.hpp`; `fog.hpp`; `environment_builder.hpp`; `grass_logic.hpp`.
  Acceptance: High goldens unchanged; switching profiles live works with clean validation; a proposed Low golden case is shown to the human before any reference is added.
  Validation: V-CPU `-L scene_renderer -L editor`; V-LIVE profile switching with timings per profile; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T008 — Rebuild the sky environment inside the frame and spread it over frames.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R6; ADR-0044 Decision 7.
  Scope: the environment builder's sky path as graph compute passes (no blocking jobs; the first build at today's frame index); later rebuilds time-sliced into a second environment swapped when complete; the builder's out-of-frame barriers removed from the sky path.
  Read: common read set; research.md RND-8 row; `scene_renderer.cpp:1490-1529`; `environment_builder.cpp`.
  Acceptance: goldens unchanged; dragging the sun shows no CPU stall in the log or timings.
  Validation: V-CPU `-L scene_renderer`; V-LIVE sun drag with timings; V-GOLDEN; V-CI.
  Evidence:
  PR:

- [ ] T009 — Converge M44 and give the human demo.
  Weight: heavy
  Depends on: T001, T002, T003, T004, T005, T005a, T005b, T006, T007, T008
  Requirements: spec.md R1-R7, R3a, R3b; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; full local suite (shared rendering); KI-0003, ADR-0006 and code-map updates; barrier-count and timing table before and after; a full-matrix CI run on the converging head.
  Read: common read set; plan.md "Human demo".
  Acceptance: every requirement has evidence; the [demo](plan.md#human-demo) runs.
  Validation: V-CPU full; V-GOLDEN all cases; V-LIVE the demo; full-matrix CI.
  Evidence:
  PR:
