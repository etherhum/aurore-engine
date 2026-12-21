# Tasks: 0046 - Jobs and data at scale

Milestone: M45
Feature-ID: F4601
Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Shared task contract

- **States** follow [the atomic template](../../templates/task-template.md); evidence lines stay under 800 characters.
- **Order:** T001, T002, T003, T004, T005, T006, T007, T008. T007 may run beside T004-T006.
- **Minimum common read:** the injected repository instructions; the constitution; PROJECT_STATUS's checkpoint; spec.md; the selected task; ADR-0045; [research.md](research.md) for the touched finding; `docs/architecture/code-map.md` for the touched slice.
- **Gates:** none beyond the decision batch ([0043 spec](../0043-architecture-layering/spec.md#execution-rule)); T007's ADR is accepted or redirected by the human.

## Atomic tasks

- [x] T001 — Run engine work on one job system.
  Weight: heavy
  Depends on: 0045:T009
  Requirements: spec.md R1; ADR-0045 Decision 1.
  Scope: `engine/core` `core::jobs` API on enkiTS (`vcpkg.json`); task graphs with dependency counters, parallel-for, wait-with-help, main-thread pinned tasks, worker count from settings, a per-OS thread hook; the frame phase graph; JobSystem v0 and `TrackedAllocator` deleted; `FrameAllocator` as job scratch; the benchmark with provenance (TD-0004).
  Read: common read set; research.md CORE-3 rows and "Job systems"; `engine/core/include/aurore/core/jobs/job_system.hpp`; `benchmarks/`.
  Acceptance: dependencies, parallel-for, nested waits, pinned tasks and shutdown with queued work are tested; the benchmark is recorded before and after.
  Validation: V-CPU `-L core`; V-STRESS; V-BENCH; V-CI.
  Evidence: 6ac484d Windows x64, MSVC Debug build and ctest --preset <preset> -L core on msvc-debug, clang-asan and clang-ubsan passed 505/505 each. tests/test_job_system.cpp covers fan-in, rejected edges, pinned descendants at shutdown, one-worker nested waits, parallel ranges, thread startup, phase order and scratch. Five cases passed --repeat until-fail:20 on clang-asan. Fixed discovery failure from the Debug CRT enkiTS DLL via mapped runtime staging (docs/setup/toolchain.md). dev.ps1 format passed 573 files.
  Evidence: docs/performance/job-system-baseline.json, msvc-release on Ryzen 9 7950X3D, seven runs each of aurore_bench_job_system at 7248576 and 6ac484d. Parallel medians 4.315 and 4.248 ms. Sequential control slower before pool creation, no speedup claim. TD-0004 resolved.
  PR: #313

- [x] T002 — Run Jolt on the engine's job pool.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2; ADR-0045 Decision 2 (amends ADR-0013 Decision 1).
  Scope: a `JobSystemWithBarrier` adapter; one pool for the engine's lifetime; `JobSystemThreadPool` removed; ADR-0013 amendment line.
  Read: common read set; research.md CORE-3 constraint row and "Jolt's job system"; ADR-0013; `jolt_physics_backend.cpp:286-301`.
  Acceptance: identical body transforms after N ticks with 1 and N workers; no thread creation per Play.
  Validation: V-CPU `-L physics -L simulation`; the real-Jolt ASan smoke (KI-0013); V-LIVE Play/Stop ten times; V-CI.
  Evidence: e19576a Windows x64, MSVC Debug and clang-asan builds, ctest --preset <preset> -L '^(core|physics|simulation)$' 628/628 each. ASan --repeat until-fail:10 on five cases (50 passes) including real Jolt simultaneous backend lifetimes, teardown and restart (KI-0013), worker-side ticks across ten worlds and 1 vs 4 workers (64 bodies x 120 ticks, identical position/quaternion bits, tests/test_physics_backend.cpp). Format 575 files. Release job benchmark seven runs, median parallel 4.053 ms (T001 4.248 ms, overlapping range).
  Evidence: e19576a MSVC Debug RX 7900 XTX, dev.ps1 editor -Scene Assets/Scenes/character_course.json -FixedStep 0.016666667 -Detach. CLI set Crate (434f55520000000a) y=4.25, 10x play start / wait-frames 65 / entity get / play stop / entity get, undo, quit. All landed at y=0.249995 and restored 4.25. One 31-worker pool log at startup, 57 stable process thread IDs sampled during cycles (build/j2-cycles.jsonl). 14 bodies, 69-76 ticks per session. %TEMP%/aurore-live-20261220-175640/editor.log and playing.png, validation=true, clean shutdown, no warnings or errors.
  Evidence: e19576a same GPU and build, aurore golden compare (editor startup changed). All 9 cases unchanged, validation=true and no Vulkan diagnostics through shutdown. Only asset warnings for ignored KHR_materials_ior, KHR_materials_specular and KHR_texture_transform on vegetation. build/j2-golden.json and build/golden-17977859038149903/*/editor.log.
  Evidence: PR #314 test-only follow-up on 5943344, same host. Reserved both vectors and made the grid axes explicit for clang-tidy. clang-tidy -p build/clang-analysis tests/test_physics_backend.cpp passed the configured gate. ctest --repeat until-fail:10 for determinism, worker-side ticks and simultaneous lifetimes passed on both msvc-debug and clang-asan (30/30 each). Engine and editor unchanged.
  PR: #314

- [x] T003 — Let a 50,000-tree forest enter Play.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3; ADR-0045 Decision 3 (amends ADR-0037 section 6).
  Scope: `PhysicsSettings` sized from the scene; one `StaticCompoundShape` body per terrain tile for trunks with a sub-shape-to-instance table; batch add and broad-phase optimisation; a kinematic list in `run_tick`; the editor's Play limit read from the backend; ADR-0037 amendment line; a scale benchmark.
  Read: common read set; research.md CORE-2 rows and "Jolt's job system and capacity"; `editor/play_session.*`; `physics_sync.cpp:240-261`; `vegetation.cpp:310-327`.
  Acceptance: 50,000 trees enter Play; the character collides with trunks; Play start and tick times recorded at 1k, 10k and 50k.
  Validation: V-CPU `-L physics -L simulation -L scene_io`; V-BENCH; V-LIVE the 50k forest on a temp Sandbox copy; V-CI.
  Evidence: 8615437 Windows x64. MSVC Debug ctest -L '^(physics|simulation|scene_io|editor)$' 813/813 and clang-asan -L '^(physics|simulation|scene_io)$' 643/643 (ASan before a by-value return in settings validation). tests/test_vegetation_collision.cpp creates 50,000 trees in 208 tile bodies, maps casts in the first, inner and last tiles to their trees and stops a character at a trunk. Also covered: all-or-none compounds, settings bounds, refusal at 65,537 bodies. dev.ps1 tidy passed 338 files, format 577.
  Evidence: docs/performance/physics-forest-baseline.json, 8615437 on Ryzen 9 7950X3D, medians at 1k/10k/50k trees. msvc-release (7 runs) physics start 0.757/4.335/19.844 ms, tick 0.0021/0.0021/0.0023 ms, p99 0.0045/0.0047/0.0052 ms. msvc-debug (3 runs) start 7.880/48.890/240.148 ms, tick 0.0405/0.0440/0.0483 ms, p99 0.1130/0.1237/0.1404 ms.
  Evidence: V-LIVE 8615437 MSVC Debug, RX 7900 XTX, validation=true, forest_scene.py scene in a temp Sandbox copy, aurore scenario run (401 ticks at 1/60 s, walking forward from frame 31). Play started with 50,000 trunks in 64 bodies (65 total), Play copy 368 ms, Stop 8.5 ms. Frames 200 and 400 show the player held at the trunk ahead, whose collider the script widens. One 31-worker pool log, no Vulkan diagnostics, only known glTF extension warnings, clean exit. %TEMP%/forest-final-184424/run.
  Evidence: An earlier scene with an unused last plant type logged VUID-vkCmdBindVertexBuffers-pOffsets-00626, an existing renderer defect recorded as KI-0024 and left out of scope. Golden foliage unchanged (build/golden-17977885287811693). The other cases are skipped because no rendering code changed and no golden case enters Play.
  PR: #315

- [x] T004 — Separate a CPU-only asset database from GPU objects.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R4; ADR-0045 Decision 4.
  Scope: `AssetDatabase` (catalog, metadata, import and authoring, CPU decode to CPU meshes, images and material assets); the glTF importer returns CPU geometry; `aurore_assets` links neither `aurore_rhi` nor `aurore_materials` (layering test extended).
  Read: common read set; research.md CORE-4 rows; `asset_manager.hpp:166-463`; `gltf_mesh_importer.cpp:937-988`.
  Acceptance: importers and decode run with no device; ids and sidecars unchanged.
  Validation: V-CPU `-L assets`; the layering test; V-CI.
  Evidence: 1693a4e Windows x64. MSVC Debug full ctest 1426/1426 and clang-asan -L '^(assets|residency)$' 441/441. aurore_asset_tests links aurore_assets alone and imports and decodes a model, texture, environment and material with no device. It also covers stable ids and byte-identical sidecars on reimport, uncommitted imports and failed loads (tests/test_asset_database.cpp). The layering test covers aurore_assets and failed as intended with a temporary aurore_rhi link. dev.ps1 tidy passed 342 files, format passed.
  Evidence: 1693a4e clang-asan editor, RX 7900 XTX, aurore golden compare, run because the mesh and texture upload path moved. All 9 cases have 0 changed pixels, validation=true, no Vulkan or ASan diagnostics through shutdown, only the known glTF extension warnings. build/golden-17977918242925775/*/editor.log. The msvc-debug editor was compiled but not linked: a running editor owned by someone else locked the file.
  PR: #318

- [x] T005 — Load and unload GPU assets asynchronously under a budget.
  Weight: heavy
  Depends on: T004, 0044:T005, 0045:T007
  Requirements: spec.md R5; ADR-0045 Decision 4.
  Scope: a residency manager with ref-counted handles and states, async decode on the pool, uploads through the upload service under a per-frame budget, LRU eviction under per-profile budgets (memory and bindless slots), unload, fallback textures; previews rebuilt on it (ADR-0022); KI-0010's unload residual closed.
  Read: common read set; research.md CORE-4 rows and "Asset systems"; KI-0010; ADR-0022.
  Acceptance: a 300-material scene loads within its budget; evicted assets reload; no frame exceeds the stated upload budget while loading.
  Validation: V-CPU `-L assets -L scene_renderer`; the texture-churn preview smoke; V-GOLDEN; V-LIVE a large scene with asset browsing and material edits; V-CI.
  Evidence: 744fbeb Windows x64. MSVC Debug full ctest 1426/1426, [gpu] 9/9, tidy and format pass. clang-asan ctest 1426/1426 on the same code before three test-only reserve calls. tests/test_residency.cpp: 300 textured materials load with every update within the 64 KiB budget and exactly at the memory and slot budgets; an evicted texture reloads with its pixels; also partial uploads, failures, cancelled loads, preview reserves, unsaved materials and scene change. Under clang-asan [gpu] aborts in the unchanged recover_frame exception path (TD-0005 pattern).
  Evidence: clang-asan editor built from the 744fbeb product code, RX 7900 XTX: golden compare, all 9 cases 0 changed pixels, validation=true, no Vulkan or ASan diagnostics (build/golden-17977947875021678/*/editor.log). The msvc-debug editor was not linked: a running editor owned by someone else held the file.
  Evidence: Live, same clang-asan editor (before the final log-line change), temp Sandbox copy with 300 materials, each with its own 1024 px texture. High: 1301 of 3072 MiB in 4.6 s, at most 8.0 of 8.0 MiB per frame. Low: scene switches and browsing hold 508-510 of 512 MiB with 793 evictions, at most 4.0 of 4.0 MiB per frame. Texture, material and mesh thumbnails appeared while scrolling; a colour-factor drag, undo, redo, a scene change with the edit unsaved, and save worked. No Vulkan or ASan diagnostics. %TEMP%/aurore-t5-live/editor*.log.
  PR: #319

- [x] T006 — Move every caller to the database and residency, and delete AssetManager.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R6; ADR-0045 Decision 4.
  Scope: the editor, samples, automation commands and thumbnails; `AssetManager` deleted; KI-0010, code map and architecture overview updated.
  Read: common read set; `aurore/assets/asset_manager.hpp` includers (44).
  Acceptance: no reference to `AssetManager`; a project saved, restarted and reloaded resolves every reference.
  Validation: V-CPU full suite; V-GOLDEN all cases; V-LIVE; V-CI.
  Evidence: 887e35f Windows x64 MSVC Debug, dev.ps1 configure/build/test and format passed, 1427/1427 tests including independent preview and scene handles (tests/test_residency.cpp). No AssetManager or asset_manager matches in engine, editor, samples, tools or tests.
  Evidence: 887e35f RX 7900 XTX, aurore golden compare, all 9 cases 0 changed pixels (build/golden-17978435372782552/*/editor.log). Golden and live logs through shutdown: validation=true, no Vulkan diagnostics, only known glTF warnings for ignored extensions.
  Evidence: 887e35f same editor, temporary Sandbox, build/t006-live/{first,second}.log. Refreshed 685 assets, saw thumbnails, changed m000 roughness to 0.348, saved, quit and restarted. All 300 mesh/material pairs unchanged, 0 unresolved, environment rebuilt, peak 8 of 8 MiB/frame. CLI file.load_scene timed out on forest_50k.json but the log confirmed completion with 0 unresolved. Ten play.play/play.stop cycles succeeded (50,000 trunks in 64 bodies), one pool.
  PR: #320

- [x] T007 — Propose the world-partition ADR with measured float error.
  Weight: light
  Depends on: T001
  Requirements: spec.md R7; ADR-0045 Decision 5.
  Scope: an ADR (PROPOSED) covering cells, chunked scene files, persistent GUIDs, terrain tiles, HLOD, streaming sources, precision (double-precision positions with camera-relative rendering, against origin rebasing) and the migration of existing scenes; a float-error table at 1, 5, 20 and 100 km from the origin with today's math; no engine code.
  Read: common read set; research.md CORE-6 row and "World partition and precision".
  Acceptance: the human accepts or redirects the ADR (a stop for the human, AGENTS.md section 7).
  Validation: state, link and contract checks.
  Evidence: dc28bc4, Windows x64 MSVC 14.51.36231 /fp:precise, temporary core::Vec3 translation probe (build/precision-t007.cpp). At 1, 5, 20 and 100 km, 0, 0, 488 and 872 of 1,000 successive 1 mm steps collapsed. Method and table in [ADR-0046](../../../docs/decisions/ADR-0046-world-partition.md#measured-translation-error).
  Evidence: Human approval on 2026-12-21 (“je valide”) of ADR-0046 option 3, including 256 m as an experimental cell size. Design only. Implementation requires a future objective.
  Evidence: 0b980f1 Windows x64 PowerShell, verify_project_state.ps1 -CheckTracked and update_state.ps1 -Check passed. Checked 26 local Markdown links and anchors across the ADR, research, ledger and checkpoint, the ADR template sections and R7 scope. Only documentation changed.
  PR: #321

- [x] T008 — Converge M45 and give the human demo.
  Weight: heavy
  Depends on: T001, T002, T003, T004, T005, T006, T007
  Requirements: spec.md R1-R7; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; full local suite; performance baselines (jobs, forest scale, load times) in `docs/performance/`; known-issues and debt updates; a full-matrix CI run on the converging head.
  Read: common read set; plan.md "Human demo".
  Acceptance: every requirement has evidence; the [demo](plan.md#human-demo) runs.
  Validation: V-CPU full; V-GOLDEN all cases; V-LIVE the demo; full-matrix CI.
  Evidence: 7724b9e Windows x64 MSVC Debug, dev.ps1 configure/build/test passed 1427/1427 (build/t8-test.log). aurore_tests "[gpu]" passed 9/9, 309 assertions (build/t8-gpu.log). Expected injected recording failures, invalid pipeline sizes and invalid bindings only. RX 7900 XTX, aurore golden compare 9/9 with zero changed pixels (build/t8-golden.json, build/golden-17978462417557233/*/editor.log). Golden and live logs through shutdown have validation=true, no Vulkan diagnostics, only known ignored glTF extension warnings.
  Evidence: Same build, [load baseline and demo](../../../docs/performance/residency-load-baseline.md). Three fresh launches, median 27.853 s to Assets loaded. Ten Play/Stop cycles with one pool, 50,000 trunks in 64 compounds, median Play copy 333.292 ms. Two material previews checked. Forward walk at 1/60 s held at the test trunk through frames 200 and 400 (build/m45-live/walk, 401 physics ticks). See also tests/test_vegetation_collision.cpp.
  Evidence: Convergence review R1–R3: T001–T003 cover enkiTS phase graph and scratch (run_frame tested independently), shared Jolt pool and worker-count determinism, settings-driven capacity, tiled compounds and character collision. Benchmarks with provenance in docs/performance/job-system-baseline.json and physics-forest-baseline.json. R4–R7: T004–T007 cover CPU-only imports and stable ids, residency limits and eviction, caller migration and restart, accepted ADR-0046. KI-0010, TD-0005 and TD-0008 reviewed. No engine changes in this review.
  Evidence: Human approval 2026-12-21 (“ok” to the recommendation to defer the dedicated Vulkan transfer queue and revisit it during world partition work). [ADR-0043 Decision 6](../../../docs/decisions/ADR-0043-backend-neutral-rhi.md) amended and RHI-8 updated. M45 keeps the graphics queue behind the upload service (engine/rhi/vulkan/src/vulkan_device.cpp). The load measurements show no upload budget overrun and do not isolate GPU transfer time.
  Evidence: aa090f5, Windows x64 PowerShell, verify_project_state.ps1 -CheckTracked, update_state.ps1 -Check, local links and git diff --check passed. Full matrix required on the final PR head before merge. Check the CI workflow_dispatch run for that SHA in GitHub Actions.
  PR: #322
