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

- [x] T001 — Extend the render graph to buffers, compute, transients and attachment load/store.
  Weight: heavy
  Depends on: 0044:T009
  Requirements: spec.md R1; ADR-0044 Decision 1 (amends ADR-0006).
  Scope: `engine/render_graph` (typed image and buffer resources, pooled transients, imports and exports with final states, raster/compute/copy passes, full usages, subresource ranges, pass culling, cycle assert, per-pass label and timestamp); `OffscreenRenderingDesc` load/store/discard in the RHI and Vulkan backend; batched Synchronization2 barriers; a shared clear constant; ADR-0006 amendment line.
  Read: common read set; research.md RND-1, RHI-5, RND-12 rows and "Metal lowering"; `engine/render_graph/*`; `rhi/sync.hpp`; `rhi/command_list.hpp`; KI-0003.
  Acceptance: CPU tests on the counting device cover transients, exports, ranges, culling, cycles and derived store ops; `lighting_demo` output unchanged.
  Validation: V-CPU `-L render_graph -L rhi`; clang-asan run of the graph tests; V-GOLDEN; V-CI.
  Evidence: 2026-12-19, code at 40f070c, Windows 11, RX 7900 XTX (driver 2.0.416), msvc-debug: CTest 1371/1371, 9 of them `-L render_graph` (targets and store ops, transient reuse and release, buffers, layers and mip levels, culling, exports, order and cycles, misuse). clang-asan: `-L render_graph` 9/9, `-L scene_renderer` 198/198. Format and clang-tidy on the changed files pass.
  Evidence: `aurore_tests "[gpu]"` 169 assertions in 8 cases with Vulkan and synchronization validation. The new `tests/test_gpu_render_graph.cpp` runs 5 frames of 8 passes (depth layers, storage image and buffer, auxiliary target, load and discard, swapchain) and reads back the loaded colour; no validation message.
  Evidence: V-GOLDEN: `aurore golden compare`, 8 scenes, 0 changed pixels, max error 0, editor logs without error. `lighting_demo`: window grabs of main (6c61c0f) and of this code, both with `elapsed_seconds` fixed at 1 in a scratch worktree, two runs each: 0 differing bytes at 1264 x 681, no validation message.
  Evidence: Live editor on a Sandbox copy (%TEMP%/aurore-live-0045-t001): terrain and vegetation scenes with Play and Stop, four window sizes, minimise, HDR import, fog, material edit and undo, previews and pass timings shown, clean quit; validation=true and no Vulkan message.
  PR: [#302](https://github.com/etherhum/aurore-engine-archive/pull/302) (sole owned PR).

- [x] T002 — Build each view's whole frame as one graph and import it in the viewport.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2; ADR-0044 Decision 2.
  Scope: `SceneRenderer::add_passes(graph, view)` with unmigrated features as opaque passes; the editor viewport, asset previews and `lighting_demo` build and execute the graph; colour and id images exported for ImGui and picking; `record_prepasses`/`record_scene`/`draw_post` deleted; no manual transition left in `viewport_panel.cpp` or `asset_preview.cpp`; KI-0003's viewport part closed.
  Read: common read set; research.md RND-1 and KI-0003 rows; `editor/viewport_panel.cpp:428-482`; `editor/asset_preview.cpp:356-371`; `samples/lighting_demo/main.cpp:458-554`; `scene_renderer.hpp:305-308`.
  Acceptance: one code path; previews, picking and resize work; goldens unchanged.
  Validation: V-CPU `-L scene_renderer -L editor`; V-LIVE Lit, Unlit, previews, resize, picking; GPU timings before and after; V-GOLDEN; V-CI.
  Evidence: 2026-12-19, code at fe936c4, Windows 11, RX 7900 XTX, msvc-debug: CTest 1371/1371. clang-asan `-L scene_renderer|render_graph` 207/207 (before b309cbb, which only moved the pass label). Format and clang-tidy on the changed files pass. `aurore_tests "[gpu]"` 169 assertions in 8 cases and `atmosphere_check` pass with no validation message.
  Evidence: V-GOLDEN on aabf4e4: `aurore golden compare`, 8 scenes, 0 changed pixels, max error 0, editor logs without error. Unlit view: `capture` of starter_scene and terrain_scene byte-identical to the build of e76325f. `lighting_demo` with `elapsed_seconds` fixed at 1: window grabs of e76325f and ffd0356, two runs each, 0 differing bytes at 1264 x 681, no validation message.
  Evidence: Live editor on Sandbox copies (%TEMP%/aurore-live-0045-t002*): picking by click in the lit and unlit views (entity, and background clears the selection), thumbnails and preview pane, three window sizes, both views side by side (the idle one only cleared), clean quit; validation=true, no Vulkan message.
  Evidence: GPU timings on vegetation_scene, e76325f against this code, 2 runs of 6 samples each: every pass within the noise of main (shadow cascade 0 0.67 ms, scene 2.1 ms, post 0.019 ms). Post first read 1.16 ms because its label included the wait for the scene pass; b309cbb records the barriers before the label.
  PR: [#303](https://github.com/etherhum/aurore-engine-archive/pull/303) (sole owned PR).

- [x] T003 — Split shadows, light culling, scene and post into feature modules.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3; ADR-0044 Decision 3.
  Scope: the module interface (`prepare`, `add_passes`, `FrameTextures`); `ShadowFeature`, `LightCullingFeature`, `SceneOpaqueFeature`, `PostFeature` under `engine/scene_renderer/src/features/`; their manual barriers removed; tests per module on the fake device.
  Read: common read set; research.md RND-7 row; `scene_renderer.cpp` shadow (1596-1700), light-culling (2056-2082) and scene/post (2267-2414) ranges.
  Acceptance: no manual barrier in these modules; goldens unchanged.
  Validation: V-CPU `-L scene_renderer`; V-LIVE; timings; V-GOLDEN; V-CI.
  Evidence: 2026-12-19, code at fd16f7c, Windows 11, RX 7900 XTX, msvc-debug: CTest 1378/1378, 6 of them new in `tests/test_scene_features.cpp` (each module alone in a graph). clang-asan `-L scene_renderer|render_graph` 214/214. The later clang-tidy fix (a null check in `Owned` and two test lines) was followed by the `[scene_renderer]` tests, format and whole-tree clang-tidy, all passing. No `transition_image` or `memory_barrier` call in `src/features/`.
  Evidence: V-GOLDEN on fd16f7c: `aurore golden compare`, 8 scenes, 0 changed pixels, max error 0. `aurore_tests "[gpu]"` 169 assertions in 8 cases and `atmosphere_check` pass with no validation message.
  Evidence: Live editor on Sandbox copies (%TEMP%/aurore-live-0045-t003*): terrain, vegetation, fog and starter scenes, play mode, three window sizes, minimize and restore, picking, thumbnails; a fresh start on fog_scene with the sun's shadows off (the map is cleared before the fog binds it); clean quits, validation=true, no Vulkan message.
  Evidence: GPU timings on vegetation_scene, 24c6a75 against this code, 2 runs of 6 samples each: light culling 0.003 ms in every sample, against 0.04 to 1.86 ms, because its label no longer includes the wait for the cascades (attribution, not less work). Other passes within the noise of main.
  PR: [#304](https://github.com/etherhum/aurore-engine-archive/pull/304) (sole owned PR).

- [x] T004 — Split atmosphere and fog into feature modules.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R3; ADR-0044 Decision 3.
  Scope: `AtmosphereFeature` (lookups, sky view, aerial perspective) and `FogFeature` (injection, history, integration) owning persistent resources imported per frame; the hand-tracked states removed.
  Read: common read set; research.md RHI-5 row (state fields); `scene_renderer.cpp` atmosphere (1285-1575) and fog (1181-1284, 2083-2186) ranges.
  Acceptance: fog history behaves as before; sky, fog and fog-heatmap cases unchanged.
  Validation: V-CPU `-L scene_renderer`; V-LIVE `fog_scene` and `sky_scene`; timings; V-GOLDEN; V-CI.
  Evidence: 2026-12-19, code at 415d2a9, Windows 11, RX 7900 XTX: msvc-debug CTest 1380/1380, clang-asan `-L scene_renderer|render_graph` 216/216 and whole-tree clang-tidy, all before one added `<utility>` include; on the commit, the `[scene_renderer]` tests and format pass. Two new module tests refuse a bind in the first sky frame and in the fog injection. `src/features/` has no manual barrier; `scene_renderer.cpp` keeps 12, all for vegetation and grass.
  Evidence: V-GOLDEN on 28da99d: `aurore golden compare`, 8 scenes, 0 changed pixels (sky: noon, sunset; fog; heatmap: clusters). `aurore_tests "[gpu]"` 169 assertions in 8 cases and `atmosphere_check` pass with no validation message.
  Evidence: Live editor on a Sandbox copy (%TEMP%/aurore-live-0045-t004): fog_scene from a fresh start, a camera cut, a moved sun and its undo, three window sizes, minimize and restore; sky_scene with a low sun; starter_scene without a sky; vegetation_scene in play mode; clean quit, validation=true, no Vulkan message.
  Evidence: GPU timings against 1c7d0d7, vegetation_scene (2 runs of 6 samples per build) and fog_scene (1 run of 6): fog injection 0.070 to 0.080 ms in every sample, against 0.068 to 0.190 ms, because its label no longer includes the waits before it. Other passes within the noise of main.
  PR: [#305](https://github.com/etherhum/aurore-engine-archive/pull/305) (sole owned PR).

- [x] T005 — Split terrain, vegetation and grass into modules and remove the last manual barriers.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R3; ADR-0044 Decisions 2-3.
  Scope: `TerrainFeature`, `VegetationFeature`, `GrassFeature` with buffer usages for indirect arguments and instance streams; `SceneRenderer` reduced to orchestration; `volume_demo` and `atmosphere_check` moved to the graph or given a documented exemption; a check that no `transition_image` or `memory_barrier` call remains in `engine/scene_renderer` (except the environment builder until T008) or `editor/`.
  Read: common read set; research.md RHI-5 and RND-7 rows; `scene_renderer.cpp` vegetation and grass (1702-2055) ranges.
  Acceptance: the check passes; grass, foliage, vegetation and terrain cases unchanged.
  Validation: V-CPU `-L scene_renderer`; V-LIVE; timings; V-GOLDEN; V-CI.
  Evidence: 2026-12-19, code at 854433d, Windows 11, RX 7900 XTX: msvc-debug CTest 1383/1383, clang-asan `-L scene_renderer|render_graph` 219/219, whole-tree clang-tidy and format. `test_graph_barriers.cpp` passes and was seen to fail on a deliberate `memory_barrier` in `editor/`; only `environment_builder.cpp` is exempt, until T008. `scene_renderer.cpp` is 483 lines (1,089 before).
  Evidence: V-GOLDEN on b230451: `aurore golden compare`, 8 scenes (grass, foliage and terrain among them), 0 changed pixels, synchronization validation on, no message. `aurore_tests "[gpu]"` 169 assertions in 8 cases; `atmosphere_check` and `volume_demo --frames 200`, both now on the graph, exit 0 with no validation message.
  Evidence: Live editor on a Sandbox copy (%TEMP%/aurore-live-0045-t005), vegetation_scene: sun shadows off, terrain moved (the grass follows), Vegetation entity deleted, each undone; play mode; three window sizes, minimize and restore; terrain_scene, starter_scene and back; clean quit, validation=true, no Vulkan message.
  Evidence: GPU timings on vegetation_scene against 7a3c62a, 2 runs of 6 samples per build: the six vegetation passes sum to about 0.023 ms (one label, 0.037 to 0.041 before) and the three grass passes to about 0.023 ms (0.027 to 0.028 before), because labels leave out the waits between dispatches. Other passes within the range of main.
  PR: [#306](https://github.com/etherhum/aurore-engine-archive/pull/306) (sole owned PR).

- [x] T005a — Alias transient memory between passes with disjoint lifetimes.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R3a; ADR-0044 Decision 1.
  Scope: lifetime intervals per transient; placement into shared VMA memory blocks; aliasing barriers and an initial discard or clear for every aliased resource; a pooling-only switch and a clobber switch; transient memory reported per frame.
  Read: common read set; research.md "Unreal RDG", "SEED Halcyon" and "Vulkan practice"; `engine/render_graph/*`; VMA aliasing in `rhi/vulkan/src`.
  Acceptance: CPU tests on the counting device cover placement and aliasing barriers; the goldens pass with aliasing on, off and with clobbering; transient memory and pass timings before and after recorded.
  Validation: V-CPU `-L render_graph -L rhi`; V-GOLDEN three ways; V-LIVE with synchronization validation; V-CI.
  Evidence: 2026-12-19, code at 345e1ee, Windows 11, RX 7900 XTX: msvc-debug CTest 1391/1391 (`tests/test_transient_memory.cpp` covers placement, aliasing barriers, layers, memory types, the modes, resizes, failed frames and exports), clang-asan `-L scene_renderer|render_graph|editor` 768/768, clang-tidy and format. These CTest and ASan runs preceded a one-line `reserve` in a test helper.
  Evidence: V-GOLDEN: `aurore golden compare --transient-memory` aliased, pooled and clobbered: 8 scenes each, 0 changed pixels, max error 0, 24 editor logs without error or validation message.
  Evidence: `aurore_tests "[gpu]"` 211 assertions in 8 cases; the graph test runs in the three modes with synchronization validation. With the waits removed on purpose, validation reports the clobbering fills (WRITE_AFTER_WRITE) but nothing in aliased mode, so only the CPU tests prove the barriers between aliased images. `atmosphere_check` and `volume_demo --frames 200` exit 0 with no validation message.
  Evidence: Transient memory (`editor.frame`, 1600x900 window): one view 9,502,720 B pooled, 9,568,256 B aliased (no gain: its two transients share a pass; alignment adds 64 KiB); with a thumbnail in the frame 10,027,008 B pooled, 9,568,256 B aliased.
  Evidence: GPU timings on vegetation_scene against 5370bdf, 2 runs of 6 samples per build: Scene HDR mean 2.031 ms before, 2.026 ms after; Post 0.018 to 0.019 ms in both; the other passes within the range of main.
  Evidence: Live editor on Sandbox copies (%TEMP%/aurore-live-0045-t005a-*) in the three modes: four window sizes, minimize and restore, play mode, terrain_scene and starter_scene, thumbnails (aliased and pooled), clean quit, validation=true, no Vulkan message; starter_scene captures byte-identical across modes.
  PR: [#307](https://github.com/etherhum/aurore-engine-archive/pull/307) (sole owned PR).

- [x] T005b — Run eligible compute passes on an async compute queue.
  Weight: heavy
  Depends on: T005a
  Requirements: spec.md R3b; ADR-0044 Decision 1.
  Scope: a second queue in the RHI when capabilities report one (fakes and capabilities updated); cross-queue waits through timeline semaphores; `AsyncCompute` scheduling with fences at producer and consumer boundaries and ownership transfers or concurrent sharing per resource; graphics-queue fallback and a switch; candidate passes marked async only where timings improve.
  Read: common read set; research.md "Unreal RDG" (async compute fences); `vulkan_device_selection.cpp` queue families; the M43 upload service's timeline semaphore.
  Acceptance: the goldens pass with async on and off; synchronization validation clean; the per-pass timing table shows the gain for each async pass (passes with no gain stay on the graphics queue).
  Validation: V-CPU `-L render_graph -L rhi -L scene_renderer`; V-GOLDEN both ways; V-LIVE with synchronization validation and timings; V-CI.
  Evidence: V-CPU: msvc-debug CTest 1396/1396; clang-asan `scene_renderer|render_graph|editor|rhi` 838/838; format; clang-tidy on the changed files.
  Evidence: V-GOLDEN: `aurore golden compare --async-compute` on and off: 8 scenes each, 0 changed pixels, max error 0; the editor logs confirm the mode.
  Evidence: `aurore_tests "[gpu]"` 301 assertions in 8 cases; the graph test runs async on and off in the three transient-memory modes with synchronization validation. With the waits between the queues removed on purpose, validation reports races in the async runs only (5 errors each), so it covers these waits. `atmosphere_check` and `volume_demo --frames 200` exit 0 with no validation message.
  Evidence: Gain per candidate (time between frames less that of a no-op control; temporary uncapped msvc-release build, 60-frame blocks in random order, mean of 2 runs; vegetation_scene 7.5 ms, terrain_scene at 3840x2160 2.6 ms): sky view and aerial perspective together -0.039 and -0.046 ms, so async; light culling +0.013 and +0.013 ms, so graphics queue. CPU-bound terrain_scene at window size (1.5 ms): the pair costs 0.009 ms.
  Evidence: Per-pass times in the same runs, graphics then async queue: sky view 0.018 to 0.021 ms and aerial perspective 0.046 to 0.052 ms on vegetation_scene, light culling 0.002 to 0.005 ms: each pass is slower alone and the pair gains only by overlapping the cascades. Fog injection reads the shadow map and feeds the scene, so it has nothing to overlap and stays on the graphics queue.
  Evidence: Debug timings on vegetation_scene against 5b2faae, 2 runs of 6 samples per build at the 60 Hz cap: Scene HDR 1.97 to 2.15 ms before and 1.44 to 1.53 ms after, the four cascades together lower too; cascade 0, which the async passes overlap, reads higher (0.63 to 0.67 ms before, 0.65 to 0.73 ms after). The GPU clock differs between the builds, so this shows no large regression, not a gain.
  Evidence: Live editor on Sandbox copies (%TEMP%/aurore-live-0045-t005b-on and -off): four window sizes, minimize and restore, play mode, terrain_scene and starter_scene, clean quit, validation=true, no Vulkan message; starter_scene captures byte-identical both ways.
  PR: [#308](https://github.com/etherhum/aurore-engine-archive/pull/308) (sole owned PR).

- [x] T006 — Cull meshes against the view and each shadow cascade on the CPU.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R4; ADR-0044 Decision 5.
  Scope: local bounds computed at mesh upload and carried into `Draw`; main-view and per-cascade culling with `box_outside_view`; `FrameStats` counters for submitted and culled draws.
  Read: common read set; research.md RND-5 row; `scene_logic.hpp:70-94,453`; `record_shadow_cascade`.
  Acceptance: tests for kept and culled boxes, including cascades without depth planes; draw counts drop on `starter_scene`; goldens unchanged.
  Validation: V-CPU `-L scene_renderer`; GPU timings before and after for the scene and shadow passes; V-GOLDEN; V-CI.
  Evidence: 2026-12-20, code at 7baa3aa, Windows 11, RX 7900 XTX: V-CPU: msvc-debug CTest 1400/1400; clang-asan `scene_renderer|render_graph|editor` 777/777; format; clang-tidy on the changed files. The new tests cover kept and culled boxes, turned, stretched and mirrored ones, unknown bounds, cascades without depth planes, and a frame's counters against its recorded draws.
  Evidence: V-GOLDEN: `aurore golden compare`, 8 scenes, 0 changed pixels, max error 0. Also 74 pairs of editor scenario captures (12 cameras in each of the 6 Sandbox scenes, 2 more in starter_scene), culling on and off through a temporary switch: every pair byte-identical, validation=true, no Vulkan message. `aurore_tests "[gpu]"` 301 assertions in 8 cases; `lighting_demo` exits 0 with no validation message.
  Evidence: Draw counts on starter_scene: 35 camera draws become 5 to 34 over 11 of those cameras (the last logged none), and 34 in the courtyard golden view. Its 136 shadow draws (34 casters, 4 cascades) stay at 135 or 136 there, because the first cascade alone is about as wide as the courtyard; from 45 m away they become 76.
  Evidence: GPU timings on starter_scene at 1920x1080, culling off then on in alternating 120-frame blocks (2 runs of 22 blocks): looking out of the courtyard (35 to 5 draws) Scene HDR 0.224 to 0.220 ms, cascades unchanged; from 45 m Scene HDR 0.051 to 0.045 ms, cascade 0 0.014 to 0.008 ms, cascade 1 0.013 to 0.009 ms, GPU frame 0.196 to 0.178 ms. vegetation_scene (4 meshes): no change beyond noise.
  PR: [#309](https://github.com/etherhum/aurore-engine-archive/pull/309) (sole owned PR).

- [x] T007 — Add quality profiles with a capability-chosen default and a runtime switch.
  Weight: heavy
  Depends on: T005, 0044:T001
  Requirements: spec.md R5; ADR-0044 Decision 4.
  Scope: `QualityProfile` (shadows, fog, sky, terrain, vegetation and grass groups; Low, Medium, High, Ultra; High = today); default from `capabilities()` and the memory budget; switch at a frame boundary with fallback to the previous profile; per-machine user settings; an editor menu and an automation command; golden runs pin High; fog memory per profile reported.
  Read: common read set; research.md RND-4 row and "Quality and scalability"; `cascade_data.hpp`; `fog.hpp`; `environment_builder.hpp`; `grass_logic.hpp`.
  Acceptance: High goldens unchanged; switching profiles live works with clean validation; a proposed Low golden case is shown to the human before any reference is added.
  Validation: V-CPU `-L scene_renderer -L editor`; V-LIVE profile switching with timings per profile; V-GOLDEN; V-CI.
  Evidence: 2026-12-20, code at 7431bb2, Windows 11, RX 7900 XTX, msvc-debug: CTest 1409/1409. clang-asan `-L scene_renderer|editor|shadows|shader_system` 811/811. Format and clang-tidy on the changed files pass. `aurore_tests "[gpu]"` 301 assertions in 8 cases and `atmosphere_check` pass with no validation message.
  Evidence: V-LIVE: 7 golden views in the editor, 8 levels in turn each (low, medium, high, ultra, low, high, ultra, high): validation=true, no error. High after a round trip is byte-identical in the 3 scenes without fog or wind. Normal starts with a temporary LOCALAPPDATA: default High, `view.quality_low` kept for the next start, a broken file ignored with a warning.
  Evidence: GPU frame in ms, Low/Medium/High/Ultra, 1920x1080: fog 0.37/0.42/0.55/0.83; courtyard 0.36/0.41/0.42/0.59; terrain 0.53/0.63/0.70/1.03; grass 3.85/6.14/6.89/7.78; foliage 4.12/5.85/6.77/7.53. Fog volumes 12.5/33.2/99.5/149.3 MB, shadow map 12.6/37.7/67.1/268.4 MB.
  Evidence: V-GOLDEN: before any reference changed, 7 of 8 scenes had 0 changed pixels and `grass` had 1 pixel off by 1/255, because the shadow filter's texel size is no longer a shader constant (twelve run-time forms give the same pixel). On 2026-12-20 the human accepted that pixel and the proposed `grass_low` case after seeing both images. With the two references, two full runs: 9 scenes, 0 changed.
  PR: [#310](https://github.com/etherhum/aurore-engine-archive/pull/310) (sole owned PR).

- [x] T008 — Rebuild the sky environment inside the frame and spread it over frames.
  Weight: heavy
  Depends on: T004
  Requirements: spec.md R6; ADR-0044 Decision 7.
  Scope: the environment builder's sky path as graph compute passes (no blocking jobs; the first build at today's frame index); later rebuilds time-sliced into a second environment swapped when complete; the builder's out-of-frame barriers removed from the sky path.
  Read: common read set; research.md RND-8 row; `scene_renderer.cpp:1490-1529`; `environment_builder.cpp`.
  Acceptance: goldens unchanged; dragging the sun shows no CPU stall in the log or timings.
  Validation: V-CPU `-L scene_renderer`; V-LIVE sun drag with timings; V-GOLDEN; V-CI.
  Evidence: 2026-12-20, code at 6960e59, Windows 11, RX 7900 XTX, msvc-debug: CTest 1409/1409. clang-asan `-L scene_renderer|render_graph|editor` 786/786. Format and clang-tidy on the changed files pass. `aurore_tests "[gpu]"` 301 assertions in 8 cases and `atmosphere_check` pass with no validation message.
  Evidence: V-GOLDEN: 9 scenes, 0 changed, also with pooled and clobbered transient memory and without the async queue. The first build stays in the second frame with a sky.
  Evidence: V-LIVE: `sky_scene` in the editor, the sun turned in each of 120 frames, validation=true and no error. CPU time of `begin_frame`, median: 0.477 ms while it turns, 0.474 ms still (max 0.751 and 0.485). Before, each rebuild blocked the CPU for 2.7 ms (median of 165 logged builds, max 13.5). The environment is swapped 23 times; its passes cost 0.12 ms of GPU time per frame (median, max 0.77) against 1.07 ms for a build in one frame. 20 frames after the sun stops, the image is identical to a scene opened with that sun.
  PR: [#311](https://github.com/etherhum/aurore-engine-archive/pull/311) (sole owned PR).

- [x] T009 — Converge M44 and give the human demo.
  Weight: heavy
  Depends on: T001, T002, T003, T004, T005, T005a, T005b, T006, T007, T008
  Requirements: spec.md R1-R7, R3a, R3b; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; full local suite (shared rendering); KI-0003, ADR-0006 and code-map updates; barrier-count and timing table before and after; a full-matrix CI run on the converging head.
  Read: common read set; plan.md "Human demo".
  Acceptance: every requirement has evidence; the [demo](plan.md#human-demo) runs.
  Validation: V-CPU full; V-GOLDEN all cases; V-LIVE the demo; full-matrix CI.
  Evidence: Code at c12a03f against spec, plan, ADR-0044 and T001-T008. R1 T001. R2 T002. R3 T003 to T005, T008 and this task. R3a T005a. R3b T005b. R4 T006. R5 T007. R6 T008. R7 the goldens below.
  Evidence: Gaps fixed: `EnvironmentBuilder` still placed 3 barriers by hand, its jobs now record graphs and `test_graph_barriers.cpp` has no exemption; `ViewDesc` names the output size (ADR-0044 Decision 6); the opaque pass kind is removed; KI-0003, ADR-0006, the audit disposition in technical-debt.md, the overview and the code map are updated. Open by decision: render scale and TAA (RND-9), GPU-driven mesh culling.
  Evidence: c12a03f, Windows 11, RX 7900 XTX: CTest 1411/1411 in msvc-debug and in clang-asan; format; clang-tidy on the changed files; `aurore_tests "[gpu]"` 301 assertions in 8 cases; `atmosphere_check` and `volume_demo --frames 200` without a validation message.
  Evidence: V-GOLDEN on c12a03f: 9 scenes, 0 changed, with aliased, pooled and clobbered transient memory and without the async queue; no diagnostic in the editor logs.
  Evidence: Before M44 (5598288) and after: manual barrier calls in the renderer and the editor 54 and 0 (research.md count); shadow draws of `starter_scene` seen from 45 m 136 and 76 (T006); transient memory of one view 9,502,720 B pooled, 9,568,256 B aliased (T005a); async queue -0.04 to -0.05 ms when GPU-bound (T005b); CPU stall per sky rebuild 2.7 ms and none (T008).
  Evidence: GPU frame in ms, same label in both builds, msvc-debug, 1920x1080, medians of 3 alternating runs of 90 frames, before and after: courtyard 0.398-0.401 and 0.399-0.403; terrain 0.792-1.068 and 0.735-0.738; grass 7.076-7.096 and 7.014-7.016; foliage 6.407-6.616 and 6.347-6.545; noon 0.481-0.508 and 0.357-0.375; fog 0.832-0.853 and 0.542-0.551. No view is slower beyond the spread. In noon, fog and terrain nearly every pass reads lower, so the GPU clock probably differs and the gain is not proven.
  Evidence: The same measure first showed courtyard 0.027 ms slower: the graph placed one barrier per cascade, so cascades waited for each other. c12a03f moves them in one batch. Frame 160 of these views is identical before and after, except one pixel of foliage off by 1/255: the size and kind of T007's accepted `grass` pixel, its cause not checked separately.
  Evidence: M44 demo: `./scripts/dev.ps1 editor -Scene Assets/Scenes/vegetation_scene.json`, the four levels switched live through the commands behind View > Quality, clean quit, validation=true, no Vulkan message; a scenario also captured each level, and another turned the sun in 120 frames of sky_scene, both clean. Repeated on a58f524.
  Evidence: Full-matrix CI: [run 50640228777](https://github.com/etherhum/aurore-engine-archive/actions/runs/50640228777) on a58f524 passed. Two runs failed before it: 50637901276 on a T007 test that compared two float computations exactly in clang-release (it now allows rounding), 50639381807 on a stale sccache server (each build now starts its own). A full run on the final head is required before delivery. Not tested in M44: another GPU vendor.
  PR: [#312](https://github.com/etherhum/aurore-engine-archive/pull/312) (sole owned PR).
