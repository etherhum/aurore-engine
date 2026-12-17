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

- [ ] T001 — Run engine work on one job system.
  Weight: heavy
  Depends on: 0045:T009
  Requirements: spec.md R1; ADR-0045 Decision 1.
  Scope: `engine/core` `core::jobs` API on enkiTS (`vcpkg.json`); task graphs with dependency counters, parallel-for, wait-with-help, main-thread pinned tasks, worker count from settings, a per-OS thread hook; the frame phase graph; JobSystem v0 and `TrackedAllocator` deleted; `FrameAllocator` as job scratch; the benchmark with provenance (TD-0004).
  Read: common read set; research.md CORE-3 rows and "Job systems"; `engine/core/include/aurore/core/jobs/job_system.hpp`; `benchmarks/`.
  Acceptance: dependencies, parallel-for, nested waits, pinned tasks and shutdown with queued work are tested; the benchmark is recorded before and after.
  Validation: V-CPU `-L core`; V-STRESS; V-BENCH; V-CI.
  Evidence:
  PR:

- [ ] T002 — Run Jolt on the engine's job pool.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R2; ADR-0045 Decision 2 (amends ADR-0013 Decision 1).
  Scope: a `JobSystemWithBarrier` adapter; one pool for the engine's lifetime; `JobSystemThreadPool` removed; ADR-0013 amendment line.
  Read: common read set; research.md CORE-3 constraint row and "Jolt's job system"; ADR-0013; `jolt_physics_backend.cpp:286-301`.
  Acceptance: identical body transforms after N ticks with 1 and N workers; no thread creation per Play.
  Validation: V-CPU `-L physics -L simulation`; the real-Jolt ASan smoke (KI-0013); V-LIVE Play/Stop ten times; V-CI.
  Evidence:
  PR:

- [ ] T003 — Let a 50,000-tree forest enter Play.
  Weight: heavy
  Depends on: T002
  Requirements: spec.md R3; ADR-0045 Decision 3 (amends ADR-0037 section 6).
  Scope: `PhysicsSettings` sized from the scene; one `StaticCompoundShape` body per terrain tile for trunks with a sub-shape-to-instance table; batch add and broad-phase optimisation; a kinematic list in `run_tick`; the editor's Play limit read from the backend; ADR-0037 amendment line; a scale benchmark.
  Read: common read set; research.md CORE-2 rows and "Jolt's job system and capacity"; `editor/play_session.*`; `physics_sync.cpp:240-261`; `vegetation.cpp:310-327`.
  Acceptance: 50,000 trees enter Play; the character collides with trunks; Play start and tick times recorded at 1k, 10k and 50k.
  Validation: V-CPU `-L physics -L simulation -L scene_io`; V-BENCH; V-LIVE the 50k forest on a temp Sandbox copy; V-CI.
  Evidence:
  PR:

- [ ] T004 — Separate a CPU-only asset database from GPU objects.
  Weight: heavy
  Depends on: T001
  Requirements: spec.md R4; ADR-0045 Decision 4.
  Scope: `AssetDatabase` (catalog, metadata, import and authoring, CPU decode to CPU meshes, images and material assets); the glTF importer returns CPU geometry; `aurore_assets` links neither `aurore_rhi` nor `aurore_materials` (layering test extended).
  Read: common read set; research.md CORE-4 rows; `asset_manager.hpp:166-463`; `gltf_mesh_importer.cpp:937-988`.
  Acceptance: importers and decode run with no device; ids and sidecars unchanged.
  Validation: V-CPU `-L assets`; the layering test; V-CI.
  Evidence:
  PR:

- [ ] T005 — Load and unload GPU assets asynchronously under a budget.
  Weight: heavy
  Depends on: T004, 0044:T005, 0045:T007
  Requirements: spec.md R5; ADR-0045 Decision 4.
  Scope: a residency manager with ref-counted handles and states, async decode on the pool, uploads through the upload service under a per-frame budget, LRU eviction under per-profile budgets (memory and bindless slots), unload, fallback textures; previews rebuilt on it (ADR-0022); KI-0010's unload residual closed.
  Read: common read set; research.md CORE-4 rows and "Asset systems"; KI-0010; ADR-0022.
  Acceptance: a 300-material scene loads within its budget; evicted assets reload; no frame exceeds the stated upload budget while loading.
  Validation: V-CPU `-L assets -L scene_renderer`; the texture-churn preview smoke; V-GOLDEN; V-LIVE a large scene with asset browsing and material edits; V-CI.
  Evidence:
  PR:

- [ ] T006 — Move every caller to the database and residency, and delete AssetManager.
  Weight: heavy
  Depends on: T005
  Requirements: spec.md R6; ADR-0045 Decision 4.
  Scope: the editor, samples, automation commands and thumbnails; `AssetManager` deleted; KI-0010, code map and architecture overview updated.
  Read: common read set; `aurore/assets/asset_manager.hpp` includers (44).
  Acceptance: no reference to `AssetManager`; a project saved, restarted and reloaded resolves every reference.
  Validation: V-CPU full suite; V-GOLDEN all cases; V-LIVE; V-CI.
  Evidence:
  PR:

- [ ] T007 — Propose the world-partition ADR with measured float error.
  Weight: light
  Depends on: T001
  Requirements: spec.md R7; ADR-0045 Decision 5.
  Scope: an ADR (PROPOSED) covering cells, chunked scene files, persistent GUIDs, terrain tiles, HLOD, streaming sources, precision (double-precision positions with camera-relative rendering, against origin rebasing) and the migration of existing scenes; a float-error table at 1, 5, 20 and 100 km from the origin with today's math; no engine code.
  Read: common read set; research.md CORE-6 row and "World partition and precision".
  Acceptance: the human accepts or redirects the ADR (a stop for the human, AGENTS.md section 7).
  Validation: state, link and contract checks.
  Evidence:
  PR:

- [ ] T008 — Converge M45 and give the human demo.
  Weight: heavy
  Depends on: T001, T002, T003, T004, T005, T006, T007
  Requirements: spec.md R1-R7; AGENTS.md sections 3 and 3bis.
  Scope: code vs spec vs plan vs tasks; full local suite; performance baselines (jobs, forest scale, load times) in `docs/performance/`; known-issues and debt updates; a full-matrix CI run on the converging head.
  Read: common read set; plan.md "Human demo".
  Acceptance: every requirement has evidence; the [demo](plan.md#human-demo) runs.
  Validation: V-CPU full; V-GOLDEN all cases; V-LIVE the demo; full-matrix CI.
  Evidence:
  PR:
