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

- [x] T001 — Report device capabilities and make CPU-visible uploads safe.
  Weight: light
  Depends on: 0043:T008
  Requirements: spec.md R1, R2; ADR-0043 Decisions 1, 6.
  Scope: `rhi::DeviceCapabilities`, `Device::capabilities()`, `frames_in_flight()`, `memory_budget()`; the compute alignment from the device limit; `CpuToGpu` bounds check and flush; `SceneRenderer::kInstanceSlots` tied to `frames_in_flight()`; capabilities in the log and the editor's session probe; fakes updated.
  Read: common read set; research.md RHI-7, RHI-11, RHI-12 rows; `rhi/device.hpp`; `vulkan_device_selection.cpp`; `vulkan_resources.cpp` (ranges).
  Acceptance: capabilities reported; an out-of-range upload fails with an error; no caller uses a private frames-in-flight constant.
  Validation: V-CPU `-L rhi -L scene_renderer`; V-LIVE; V-GOLDEN; V-CI.
  Evidence: b5da636 Windows x64, scripts/dev.ps1 configure/build/test msvc-debug. Full suite for widely included Device and fake headers passed 1366/1366 (195 rhi, 195 scene_renderer, 587 editor). test_rhi_volumes covers overflow, exact end, null source and different storage alignments. test_scene_renderer_post compares 1 vs 3 slots and rejects 0. test_session_commands checks a changing budget. Format passed 512 files. Changed-file tidy passed 150 translation units and the final vulkan_resources.cpp recheck, with nonfatal warnings. Initial MSVC build exposed the Winspool DeviceCapabilities macro collision, resolved in the RHI and Vulkan headers.
  Evidence: b5da636 MSVC Debug Vulkan RX 7900 XTX, standalone local build/m43-upload.cpp and m43-driver.log. Device::create without a surface, validation=true. A 16-byte CpuToGpu vertex buffer accepted 4 bytes at offset 12 and 0 at 16. Offsets 13 and SIZE_MAX threw std::out_of_range before copying. No validation diagnostics. Noncoherent hardware and a driver without VK_EXT_memory_budget were not tested. Direct and staged writes flush while mapped (vulkan_resources.cpp).
  Evidence: b5da636 same GPU, scripts/dev.ps1 editor -Scene Assets/Scenes/terrain_scene.json -FixedStep 0.016 -Detach, %TEMP%/aurore-live-20261217-215949/editor.log. CLI run editor.frame and startup log agree on Vulkan, SPIR-V, 2 frames, 256 B push constants, 16 B uniform and 4 B storage alignment. Driver budget 24902430720 B, usage 336773120 B then 339001344 B in Play. Capture terrain.png and Play/Stop succeeded. Validation enabled, no warnings or errors through shutdown.
  Evidence: b5da636 same GPU, aurore golden compare (shared RHI and instance path), build/golden-17975411689509207. All 8 scenes passed with zero changed pixels and zero mean and max error. All editor.log files show validation=true and instance destruction. No Vulkan diagnostics, only known KHR_* glTF import warnings in foliage and grass. No reference updates.
  PR: [#293](https://github.com/etherhum/aurore-engine-archive/pull/293) (sole owned PR).

- [x] T002 — Size push constants per pipeline and survive a failed frame.
  Weight: light
  Depends on: T001
  Requirements: spec.md R3; ADR-0043 Decisions 2, 7.
  Scope: `GraphicsPipelineDesc::push_constant_size` checked against capabilities; the renderer states its sizes; the `render_frame` guard; a typed device-lost error; KI-0004's backend table and KI-0018 items updated.
  Read: common read set; research.md RHI-4, RHI-9 rows; `vulkan_pipeline.cpp` (ranges); `vulkan_device.cpp` frame loop.
  Acceptance: a test throws inside the record callback and the next frame completes; the fixed 128 B graphics range is gone.
  Validation: V-CPU `-L rhi -L scene_renderer`; a GPU test; V-LIVE; V-GOLDEN; V-CI.
  Evidence: ec91d73 Windows x64 msvc-debug. Full CTest suite 1368/1368, including the shared fakes, which now refuse a push larger than the pipeline declared. test_rhi_types covers the size rule and the typed device-lost error. clang-format clean on the changed files; clang-tidy exit 0 on the changed sources and every vulkan_*.cpp (run directly, not through scripts/dev.ps1 tidy). atmosphere_check passed and volume_demo rendered 120 frames, both with validation on and no diagnostics.
  Evidence: ec91d73 RX 7900 XTX, validation=true, hidden test `aurore_tests "[gpu]"` (tests/test_gpu_frame_recovery.cpp), 40 assertions. Six throwing frames (at once, inside an open pass and labels, after a recorded clear; each on two consecutive frames) rethrow, leave the target image unchanged, and the next frames complete with the expected pixels. A push size over the 256 B device limit is refused. No validation diagnostics. Not tested: a real device loss, a failing recovery submission, and the content of uploads queued in a dropped frame.
  Evidence: same GPU and engine code, `aurore golden compare`, build/golden-17975842701842472. All 8 scenes zero changed pixels, validation on, no Vulkan diagnostics through shutdown. Live editor on vegetation_scene (Viewport: Edit, Play, Stop, quit) and a lit scenario replay with Play (frames 10, 70, 80): correct images, only the known KHR_* glTF warnings.
  PR: [#294](https://github.com/etherhum/aurore-engine-archive/pull/294) (sole owned PR).

- [x] T003 — Load shaders as backend blobs by name and probe Metal output.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R4; ADR-0043 Decision 4.
  Scope: `rhi::ShaderBlob`; build manifest from `AuroreShaders.cmake`; `shader_system::ShaderLibrary`; renderer, environment builder, samples and tests stop naming `.spv`; compiler and hot reload take the target from the device; one `ShaderStage` enum; the Metal-source probe with an expected-failure list recorded in this folder.
  Read: common read set; research.md RHI-3, RND-2 rows and "Slang and Metal"; `engine/shader_system`; `cmake/AuroreShaders.cmake`; `rhi/pipeline.hpp`.
  Acceptance: no `.spv` literal outside `shader_system` and the build; SPIR-V bytes unchanged; the probe result recorded; hot reload still works.
  Validation: V-CPU `-L shader_system -L scene_renderer`; V-LIVE hot reload; V-GOLDEN; V-CI.
  Evidence: f99c786 Windows x64 msvc-debug, full CTest suite 1374/1374. New: test_shader_library (names, defines in any order, missing permutation or format, malformed manifest, every lit permutation), shader_module_error and a compile to Metal source. The three hot-reload tests pass with the format as a parameter (real watcher and slangc). No application creates the watcher, so there was no live hot-reload check in the editor. `git grep` finds no `.spv` or `.spirv` in engine, editor, samples, tests or tools outside engine/shader_system. Format clean. The full clang-tidy run (310 files) blocked 2 files; both exit 0 after the fix.
  Evidence: SPIR-V unchanged: the 64 files of the four shader directories were deleted, rebuilt and compared by SHA-256 with main's build, all identical. Metal probe (tests/test_metal_probe.cpp, slangc 2026.13.1): 36 of 61 permutations produce Metal source, 25 expected failures in metal-probe-failures.txt, cause and table shapes in research.md "Metal probe". Replacing one list entry made the test fail for the unlisted failure and for the listed shader that compiles. Not tested: Apple's compiler on the emitted source.
  Evidence: f99c786 RX 7900 XTX, validation=true, `aurore golden compare`, build/golden-17976158117010194: all 8 scenes zero changed pixels, no Vulkan diagnostics, only the known KHR_* glTF warnings. `aurore_tests "[gpu]"` 40 assertions passed. Before the tidy fix (a constructor parameter passed by reference): volume_demo 120 frames, atmosphere_check and triangle_demo exit 0 without diagnostics; live editor on vegetation_scene (edit, Play, Stop, quit, default unlit view) with a clean log.
  PR: [#295](https://github.com/etherhum/aurore-engine-archive/pull/295) (sole owned PR).

- [x] T004 — Generate the C++ side of GPU layouts from Slang.
  Weight: heavy
  Depends on: T003
  Requirements: spec.md R5; ADR-0043 Decision 3.
  Scope: shared Slang layout modules; a reflection-to-C++ generator in the build; generated headers replacing `MaterialParams`, `EnvironmentParams`, `AtmosphereParams`, `FogParams`, `LightData`, `ShadowCascadeData`, `TerrainParams`, `VegetationParams`, the 15 push-constant structs and the cluster and cap constants; duplicate shader definitions replaced by imports; code-map contract traps updated.
  Read: common read set; research.md RHI-15, RND-3 rows; `scene_renderer.cpp:27-220`; the reflection-offset tests; KI-0004, KI-0017.
  Acceptance: one definition per layout (grep); changing a Slang field without regenerating fails the build; behavior unchanged.
  Validation: V-CPU `-L shader_system -L lighting -L scene_renderer`; V-GOLDEN; V-CI.
  Evidence: 369ab74 Windows x64, scripts/dev.ps1 build/test/format msvc-debug. Full CTest 1379/1379 (5 new in test_gpu_layouts.cpp: module parsing, probe, gaps, defaults and strides, refused layouts, and every built permutation's reflected records and push constants against the layout modules). Format passed 522 files. Grep finds the records, push constants, grid and caps only in shaders/layouts/; C++ has aliases. dev.ps1 tidy passed for 313 files (clang-analysis).
  Evidence: mutations on msvc-debug. AtmosphereParams grown by 16 B: C2607 static assertion in atmosphere.hpp. LightData::range renamed: the shaders fail. A renamed pad: C7559 in environment_builder.cpp. A comment-only edit reruns the 10 generator steps and compiles no C++; an unchanged tree does nothing. Timestamps drive the rebuild as for any source.
  Evidence: SPIR-V of 369ab74 against main f8e606b (spirv-opt --strip-debug --canonicalize-ids): 7 of 64 files byte-identical, 52 identical without names, 5 differ only in the push-constant block type (textured_mesh, foliage_mesh, grass and both terrain vertex stages now declare the full block instead of a prefix). The Metal probe list is unchanged (25 entries).
  Evidence: 369ab74 MSVC Debug Vulkan RX 7900 XTX, aurore golden compare (shared rendering path), build/golden-17976240898879899: all 8 scenes zero changed pixels, zero error; validation=true, no diagnostics, only known KHR_* glTF warnings. aurore_tests "[gpu]" 40 assertions passed. volume_demo --frames 120 and atmosphere_check exit 0, 0 failures (CPU against GPU), no diagnostics.
  Evidence: same revision and GPU, scripts/dev.ps1 editor -Scene vegetation_scene, %TEMP%/aurore-live-20261218-210404/editor.log: Play (62 bodies), 120 frames, capture, Stop and quit succeeded, clean log. The captured view shows terrain and the player, no grass: foliage and grass drawing is covered by the golden cases, the grass pushers by test_grass.cpp only.
  PR: [#296](https://github.com/etherhum/aurore-engine-archive/pull/296) (sole owned PR).

- [x] T005 — Route every upload, compute job and readback through one upload service.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R6; ADR-0043 Decisions 6, 8.
  Scope: `UploadService` (staging ring, batched frame-start copies, timeline semaphore, in-place path for host-visible device-local memory); the three upload paths, compute jobs and readback share one submit helper; timeline semaphores enabled.
  Read: common read set; research.md RHI-8 row and "Uploads and memory budget"; `vulkan_resources.cpp` (ranges); `vulkan_compute_job.cpp`; `vulkan_device.cpp:608-655`.
  Acceptance: no per-call command pool or fence remains in `vulkan_resources.cpp`; texture import, previews and capture still work; synchronization validation clean.
  Validation: V-CPU `-L rhi -L assets`; V-LIVE import, preview and capture with synchronization validation; V-GOLDEN; V-CI.
  Evidence: cafa4e3 Windows x64, scripts/dev.ps1 build/test/format msvc-debug. Full CTest 1383/1383. New: test_upload_service.cpp (staging-ring space and reuse, a 20000-step random check that live ranges never overlap, the in-place memory rule) and the upload value in test_deletion_queue.cpp. clang-tidy passed for all 315 files at adb5f35 and for the files changed after it at cafa4e3. Grep: the only command pools left are the frame context's and the upload service's, the only fences the frames'.
  Evidence: cafa4e3 RX 7900 XTX (in-place uploads: true), validation=true with synchronization validation, aurore_tests "[gpu]": 132 assertions in 6 cases, no diagnostics. They read back buffers, mipped textures and a cube after ring wraps, uploads larger than the ring, overlapping writes and a throwing job, and destroy resources whose upload is pending. At adb5f35 five mutations each failed the suite: no copy-to-copy barrier, no batch barriers, no upload value on deletion, wait_idle without a flush, always in place.
  Evidence: A temporary fault injection (not committed) made submissions fail in flush, a job, render_frame, wait_idle and the destructor: the caller got the exception, the next submission carried the uploads and validation stayed clean. Not tested: a real failed submission or device loss, a device without host-visible device memory (that path runs here only for buffers already submitted), noncoherent memory.
  Evidence: cafa4e3 same GPU, aurore golden compare (shared rendering path), build/golden-17976308561564422: all 8 scenes zero changed pixels. Every editor.log has validation=true, instance destruction and no Vulkan diagnostic or error.
  Evidence: adb5f35 (cafa4e3 changes only the failed-submission path) same GPU, live editor on vegetation_scene, %TEMP%/aurore-live-20261218-224632: imported a glTF model and an HDR environment, Play/Stop, capture, five scene loads, quit. A window grab shows the Assets previews, including the new environment. Log clean: only KHR_* glTF warnings and texture files missing beside the test model. atmosphere_check (0 failures, CPU against GPU) and volume_demo --frames 120 exit 0 without diagnostics.
  PR: [#297](https://github.com/etherhum/aurore-engine-archive/pull/297) (sole owned PR).

- [x] T006 — Add parameter blocks and a bindless table, and move compute jobs onto them.
  Weight: heavy
  Depends on: T002, T004
  Requirements: spec.md R7; ADR-0043 Decision 2.
  Scope: parameter-block layouts and groups from reflection; `CommandList::bind_group`; the bindless table as an RHI object with membership tracking and a capability-bounded variable count; environment build, atmosphere and volume-demo compute jobs migrate (a mip chain in one job); the fixed compute slots (set 1) deleted; fakes implement the new calls.
  Gate: cleared 2026-12-18. The human chose separate textures plus a small set of samplers for the bindless table ("Use separate samplers"), over a fixed-size table of texture and sampler pairs (research.md, "Metal probe").
  Read: common read set; research.md RHI-2, RHI-10, RHI-13 rows and "Slang's binding guidance"; `rhi/descriptor.hpp` (ranges); `vulkan_descriptors.cpp` (ranges); the T003 probe report.
  Acceptance: set 1 gone; the environment build's dispatch count drops; the atmosphere CPU-versus-GPU comparison passes.
  Validation: V-CPU `-L rhi -L scene_renderer`; `samples/atmosphere_check`; V-LIVE; V-GOLDEN; V-CI.
  Evidence: b01a866 Windows x64, scripts/dev.ps1 build/test/format msvc-debug. Full CTest 1386/1386; clang-tidy passed for all 317 project files (later edits: comments and test_bind_group.cpp, left to CI). New: test_bind_group.cpp (stage merging, group validation, table members, the fake), parameter-block and Metal reflection cases, and a SPIR-V check that the bindless index keeps its NonUniform decoration. Grep: ComputeJobDesc, bind_compute_resources and the fixed compute slots are gone. The Metal probe list is empty (25 entries before).
  Evidence: Acceptance "dispatch count drops": what drops is the blocking compute submissions, 16 to 2 for a first environment build and 15 to 1 for a later one. The dispatch calls are unchanged (one per level). Set 1 is gone for compute; graphics pipelines keep the pass inputs there until T008.
  Evidence: b01a866 RX 7900 XTX, validation=true with synchronization validation, aurore_tests "[gpu]": 151 assertions in 7 cases, no diagnostics. The new case binds 500 groups in each of three jobs and runs a cube mip chain in one job, then reads both back. Seven injected faults each failed the suite: source or destination level ignored, buffer offset ignored, arena not growing, buffer kind ignored, index decoration lost, wrong downsample source.
  Evidence: b01a866 same GPU, aurore golden compare (shared rendering path), build/golden-17976662746485473: all 8 scenes zero changed pixels. Every editor.log has validation=true, instance destruction and no Vulkan diagnostic or error. Sky build 3.4 to 3.9 ms (5.2 to 8.4 ms in the two runs before), sample HDR 5.9 ms (7.4 and 7.7 ms). Parsing reflection at load adds about 0.1 to 0.2 s to a Debug editor start.
  Evidence: Same GPU, same code but for comments, live editor with the lit Renderer tab, %TEMP%/aurore-live-t006-lit: six sun changes (each rebuilt the sky environment), five scene loads, Play/Stop, HDR import, three resizes, quit with exit 0. Log clean: only KHR_* glTF warnings. atmosphere_check (0 failures, CPU against GPU) and volume_demo --frames 120 exit 0 without diagnostics. Not tested: a device whose bindless limit is below 16384, a full table on the GPU, Metal beyond slangc emitting source.
  PR: [#298](https://github.com/etherhum/aurore-engine-archive/pull/298) (sole owned PR).

- [x] T007 — Move lights, shadows, environment and atmosphere into a renderer-owned frame block.
  Weight: heavy
  Depends on: T005, T006
  Requirements: spec.md R8; ADR-0043 Decision 5.
  Scope: lights, clusters, cascades, the shadow map, environment and atmosphere become renderer-owned resources in a frame/view parameter block; the matching `Device` calls, binding-state classes and "dirty then wait for all fences" blocks deleted.
  Read: common read set; research.md RHI-1 row; `rhi/device.hpp:131-303`; `vulkan_descriptors.hpp:152-300`; `scene_renderer.cpp` lighting and shadow ranges.
  Acceptance: those calls are gone from `Device`; the noon, sunset, courtyard and cluster cases unchanged; dragging the sun works.
  Validation: V-CPU `-L rhi -L lighting -L shadows -L scene_renderer`; V-LIVE sun drag; V-GOLDEN; V-CI.
  Evidence: f2f1ae7 Windows x64, scripts/dev.ps1 build/test/format/tidy msvc-debug: full CTest 1376/1376, clang-tidy passed for 317 project files. Grep: the nine Device calls, EnvironmentBindingState and AtmosphereBindingState are gone from engine/rhi; set 0 keeps bindings 1 and 15 to 18. New or rewritten cases: the frame block's records, slices and shadow map, two renderers sharing no state, the block's reflected layout in every shading pass, groups naming attachments. The cases of the deleted classes and calls went with them.
  Evidence: Golden, first result not zero: 1 to 13 pixels changed by one level in seven scenes, twice the same. The SPIR-V float operations matched main's in every shader. The cause was a helper that rebuilt the whole environment record around the sky's separate diffuse coefficients. Each shader now loads only the coefficients it uses. References and thresholds are unchanged.
  Evidence: f2f1ae7 RX 7900 XTX, aurore golden compare (shared rendering path), build/golden-17976784975361731: all 8 scenes zero changed pixels. Every editor.log has validation=true, instance destruction and no Vulkan diagnostic or error. aurore_tests "[gpu]": 151 assertions in 7 cases, no diagnostics.
  Evidence: Same GPU and code, live editor with the lit Renderer tab, %TEMP%/aurore-live-t007: 72 consecutive sun rotations through the CLI (73 sky builds), three window resizes, five scene loads, Play/Stop, HDR import, asset previews in a window grab, quit with exit 0. Log clean: only KHR_* glTF warnings. The first vegetation_scene load (43 s of Debug import) outlasted the CLI's 15 s limit; repeated later, it replied normally. lighting_demo closes with exit 0 and clean validation.
  Evidence: f2f1ae7 atmosphere_check (0 failures, CPU against GPU) and volume_demo --frames 120 exit 0 without diagnostics. Not tested: the sun gizmo dragged by mouse, another GPU vendor, injected faults, frame time before and after.
  PR: [#299](https://github.com/etherhum/aurore-engine-archive/pull/299) (sole owned PR).

- [x] T008 — Move the remaining features and delete the global descriptor set.
  Weight: heavy
  Depends on: T007
  Requirements: spec.md R8; ADR-0043 Decision 5.
  Scope: fog, terrain, vegetation, grass, materials and pass inputs move; the 19-binding set, its constants and the descriptors constructor go; shaders carry no `vk::binding`; the descriptor code becomes table-driven.
  Read: common read set; research.md RHI-1, RHI-2, RHI-14 rows; `rhi/descriptor.hpp`; `vulkan_descriptors.cpp`; fog, terrain and vegetation ranges of `scene_renderer.cpp`.
  Acceptance: `grep vk::binding shaders` is empty; `Device` names no renderer feature; descriptor code under about 300 lines.
  Validation: V-CPU `-L rhi -L scene_renderer -L editor`; V-LIVE terrain and vegetation scenes; V-GOLDEN; V-CI.
  Evidence: a4cab43 Windows x64, scripts/dev.ps1 build/test/format/tidy msvc-debug: full CTest 1368/1368, format passed for 532 files. clang-tidy over all 315 translation units refused two memcmp of float records in tests; both now compare bytes explicitly and the two files pass.
  Evidence: Acceptance: grep vk::binding shaders is empty, and a new CTest case keeps it so. Device has no material, fog, terrain or vegetation call. The 19-binding set, the pass-input set and their files are deleted. The descriptor code left is vulkan_bind_groups.cpp (281 lines, generic, from reflection) and vulkan_bindless_table.cpp (113 lines). The cases of the deleted classes and calls went with them; new cases cover a frame's own copy of the material records, the scene block's layout, removed fog and preview renderers without fog.
  Evidence: a4cab43 RX 7900 XTX, aurore golden compare (shared rendering path), build/golden-17976878871989363: all 8 scenes zero changed pixels, no Vulkan diagnostic or error in the 8 editor logs. aurore_tests "[gpu]": 151 assertions in 7 cases.
  Evidence: Same GPU, live editor with validation on, lit Renderer tab, %TEMP%/aurore-live-t008-lit: terrain and vegetation scenes with Play/Stop (62 bodies), foliage close-up, three window resizes, minimise and restore, HDR import, fog scene, MaterialRef change and undo, asset previews in a window grab, clean quit. Log clean: only KHR_* glTF warnings. The Viewport (unlit) tab ran the same scenes clean; it draws no plants or grass, as before this task, because viewport_panel.cpp runs the culling passes only for the lit view.
  Evidence: Run before the last comment-only edits: atmosphere_check (CPU against GPU), volume_demo --frames 120 and lighting_demo exit 0 without diagnostics. Not tested: another GPU vendor, injected faults, frame time before and after.
  PR: [#300](https://github.com/etherhum/aurore-engine-archive/pull/300) (sole owned PR).

- [x] T009 — Converge M43 and give the human demo.
  Weight: heavy
  Depends on: T001, T002, T003, T004, T005, T006, T007, T008
  Requirements: spec.md R1-R9; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; full local suite and full golden suite; the Metal probe report; KI-0004, KI-0017, KI-0018, code map and architecture overview updated; a full-matrix CI run on the converging head.
  Read: common read set; plan.md "Human demo".
  Acceptance: every requirement has evidence; the [demo](plan.md#human-demo) runs.
  Validation: V-CPU full; V-GOLDEN all cases; V-LIVE the demo; full-matrix CI.
  Evidence: 5598288, code vs spec, plan, ADR-0043 and T001-T008, by grep and by reading the new backend code (upload service, bind groups, bindless table, frame loop and recovery): no defect found. R1 T001, no private frame-count or alignment constant outside the backend. R2 T001. R3 T002. R4 T003, no .spv name outside shader_system, one ShaderStage. R5 T004, every shared record in shaders/layouts. R6 T005, one pool and one submit outside the frame's. R7 T006. R8 T007 and T008, no vk::binding and no feature call in Device. R9 the goldens below.
  Evidence: Gaps fixed: two stale RHI header comments, the Metal probe report, the M43 audit disposition in docs/technical-debt.md, KI-0017, KI-0018 and the architecture overview. KI-0004 was updated by T004 and T008. Still open by decision: RHI-10, RHI-11 and RHI-14 in part (technical-debt.md).
  Evidence: 5598288 Windows x64 msvc-debug: full CTest 1368/1368, format passed for 532 files. Metal probe: all 61 permutations of 37 shaders compile to Metal source, empty failure list. Not checked by Apple's compiler.
  Evidence: 5598288 RX 7900 XTX, aurore golden compare, build/golden-17976960229949948: all 8 scenes zero changed pixels, max and mean error 0, no Vulkan diagnostic in the 8 editor logs. aurore_tests "[gpu]": 151 assertions in 7 cases.
  Evidence: M43 demo, same build and GPU, %TEMP%/aurore-live-t009: vegetation_scene in the Renderer tab with its 13 GPU pass timings (window grab), Play with 62 bodies and Stop, clean quit. The log prints the capabilities and the 24902430720 B budget; editor.frame reports the same. validation=true, no Vulkan message or error.
  Evidence: GPU pass times before M43 (b14265d) and after (5598288), msvc-debug, vegetation_scene, 1600 x 900 window, alternating runs, 12 single-frame samples each, in ms: cascade 1 2.18-2.53 and 2.23-2.59, cascade 2 2.65-4.13 and 2.67-4.61, cascade 3 2.39-5.14 and 2.59-4.68, scene HDR 1.64-2.15 and 1.79-2.16, light culling 1.69-2.28 and 0.04-1.94. No pass is slower beyond the spread. Cascades 2 and 3 and the new light culling take two distinct values from frame to frame; the cause was not investigated. CPU frame time was not compared.
  Evidence: Full-matrix CI on 5598288: run 50508166796, five presets, whole-tree clang-tidy, format and state checks passed. A second full run on the final head is required before delivery. Not tested in M43: another GPU vendor.
  PR: [#301](https://github.com/etherhum/aurore-engine-archive/pull/301) (sole owned PR).
