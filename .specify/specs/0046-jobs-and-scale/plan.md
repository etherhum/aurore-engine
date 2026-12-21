# Plan: 0046 - Jobs and data at scale (M45 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Authority and starting boundary

- [ADR-0045](../../../docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md) owns the design (it amends ADR-0013 Decision 1 and ADR-0037 section 6); [research.md](research.md) holds the findings and sources.
- Starts after M44 (0045:T009): the upload service (0044:T005) and `QualityProfile` (0045:T007) exist.

## Order and slices

1. **T001** `core::jobs` on enkiTS (`vcpkg.json` entry), the frame phase graph, the thread hook, the allocator decision, the benchmark with date, CPU, preset and revision.
2. **T002** the Jolt `JobSystemWithBarrier` adapter; one pool for the engine's lifetime; ADR-0013 amendment line; a determinism test with 1 and N workers.
3. **T003** `PhysicsSettings`, tile compounds with a sub-shape-to-instance table, batch add and broad-phase optimisation, a kinematic list, the editor cap from the backend; a scale benchmark at 1k, 10k and 50k trees (Play start, median and p99 tick, Debug and Release noted); ADR-0037 amendment line.
4. **T004** `AssetDatabase` and CPU importers; `aurore_assets` links neither `aurore_rhi` nor `aurore_materials` (checked by M42's layering test).
5. **T005** the residency manager on the job pool, the upload service and profile budgets; previews rebuilt on it (ADR-0022).
6. **T006** callers move; `AssetManager` deleted; KI-0010, code map and architecture docs updated.
7. **T007** the world-partition ADR (light; can run beside T004-T006); the human accepts or redirects it.
8. **T008** convergence.

## T001 implementation notes

`jobs::Pool` takes the worker count and platform startup hook in `Settings`.
The default reserves the main thread and starts at least one worker.
Graph edges name earlier nodes. A common entry initialises enkiTS counters
before dispatch. Input and render preparation are pinned to the main thread.
The middle phases may run on any pool thread. A phase must join its children
before returning if the next phase needs their results. Only wait for descendants
inside a job. Submitted tasks stay owned through the next main-thread drain,
which joins successive batches including pinned descendants before resetting
each thread's scratch. T002 owns engine lifetime and Jolt integration.

## T002 implementation notes

The editor first calls `core::jobs::engine_pool()` on the main thread at startup.
Its process-lifetime pool serves each new Play world. The explicit factory
overload borrows a pool for controlled worker counts in tests. One adapter per
world keeps Jolt barriers local and captures a reference to every queued job.
Jolt can finish the job on the waiting thread before its wrapper runs. Each
tick therefore joins the world's wrappers, including newly queued children,
before returning. Explicit joins retire pool ownership immediately so the
editor need not drain unrelated jobs or retain completed work across ticks.
The sanitizer builds stage the matching enkiTS DLL for the editor too.

## T003 implementation notes

`physics::settings_for_scene` sizes a backend from its body counts: half as many
bodies again (at least 1024 more) and Jolt's sample ratios of pairs and contacts
per moving body. Contacts stop growing at 16,384 moving bodies to bound the memory.
Beyond that a tick can fail, which stops Play with a message. `kMaxBodies` is
65,536, a working limit far below Jolt's own. The solver workspace falls back to
the heap instead of aborting when it is full.

`world::tree_trunk_tiles` is the one grouping rule, on a 64 m grid through the
world origin. `create_static_compounds` adds all tiles in one batch or none. Each
sub-shape carries its part index, which `SphereCastHit::part` reports and
`PhysicsSync::tree_instance` maps to the vegetation instance.

[forest_scene.py](forest_scene.py) writes the 50,000-tree scene of the live check
into a temporary Sandbox copy.

## T004 implementation notes

`assets::AssetDatabase` owns the project, catalog, imports, authoring and decoding.
Loads return `LoadResult<T>`, an expected value whose error keeps the existing
`ResolveStatus` and cause. `PendingImport` holds a file's identity until `commit()`,
so a failed decode or GPU upload still removes the sidecar it created.

The GPU side moved to a new module, `engine/residency`: `MeshAsset`, `upload_mesh`,
and `AssetManager` as a facade over the database. Its callers changed include paths
only. It keeps the `aurore::assets` namespace until T006 deletes it. T005 builds the
residency manager in this module.

The stb_image implementation has its own target, `aurore_stb_image`, because it was
compiled into the RHI. `aurore_asset_tests` links `aurore_assets` alone, so a hidden
RHI dependency fails at link time.

## T005 implementation notes

[ADR-0045's as-built section](../../../docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md#as-built-by-0046t005-2026-12-20-decision-4-residency)
records the design. `AssetManager` is now a thin layer that holds handles for the open
scene. Its `resolve*` calls complete before they return; scene loads use `stream*`, which
report a bad file at once and upload through `update()`. A recorded scenario completes
every load first, so golden frames do not depend on timing. T006 replaces the layer by
handles held by the callers.

## T006 implementation notes

The editor owns the database, residency manager and scene handles in that order.
`editor::SceneAssets` keeps the handles needed for drawing and editing, including
built-ins and unsaved materials across scene changes. The database handles catalog
and authoring operations. The browser reads the catalog and residency statistics
directly. Its refresh also drops failed texture requests so they can be retried.
Previews acquire their own handles and release them independently of scene changes.
The samples and automation commands had no separate asset service to migrate.

## Validation protocols

- V-CPU: `./scripts/dev.ps1 test -Label core|physics|simulation|assets|scene_renderer` as touched; the full suite for T006.
- V-STRESS: job-system stress tests (nested waits, shutdown with queued work, one-worker mode) under clang-asan; there is no ThreadSanitizer on Windows.
- V-BENCH: benchmarks with provenance, before and after.
- V-GOLDEN: all registered cases for T005-T006 (shared rendering path) and T008 (convergence). There are nine at T008.
- V-LIVE: [live-editor-check](../../../.agents/procedures/live-editor-check.md): Play/Stop ten times (one pool), the 50k forest, a large scene with asset browsing and material edits.

## Risks

- Scheduler bugs (re-entrant `WaitForJobs`, lost wake-ups) are hard to catch without ThreadSanitizer.
- enkiTS's macOS path is tested less often; M46 runs the job tests on the Mac.
- Async loading touches undo, previews and material edits; edits stay on resident handles.
- If M43 or M44 slips, residency falls back to synchronous loading after asking the human.

## Human demo

At M45 convergence (T008), on the RX 7900 XTX:

1. From the repository root, run `./scripts/dev.ps1 editor -Detach`. Use the printed work directory in `python .specify/specs/0046-jobs-and-scale/forest_scene.py "<work>/Sandbox/Assets/Scenes"`. Open `forest_50k.json` from that folder in the editor. The generator writes only into this temporary project.
2. Select the **Renderer** tab to see the foliage. Press Play, click inside the view and walk forward toward the trunk at (0, −4) in XZ. Its collider is deliberately widened for this check. Expect the character to stop and the log to show 50,000 trunks in 64 bodies. Press Escape to release the mouse, then Stop. Compare the Play copy time with the [live measurement](../../../docs/performance/residency-load-baseline.md), separately from the physics-only benchmark. Repeat Play/Stop and check for a single pool startup.
3. In Assets, select materials and inspect the previews. In the printed editor log, find `Assets loaded` and check resident bytes, evictions and peak upload bytes against the profile. The upload cap applies to residency updates. It cannot guarantee a frame time.
4. Read [ADR-0046 and its float-error table](../../../docs/decisions/ADR-0046-world-partition.md#measured-translation-error).
5. Caveat: real GPU needed; Debug and Release timings differ.
