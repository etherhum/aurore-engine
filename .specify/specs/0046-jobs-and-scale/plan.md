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

## Validation protocols

- V-CPU: `./scripts/dev.ps1 test -Label core|physics|simulation|assets|scene_renderer` as touched; the full suite for T006.
- V-STRESS: job-system stress tests (nested waits, shutdown with queued work, one-worker mode) under clang-asan; there is no ThreadSanitizer on Windows.
- V-BENCH: benchmarks with provenance, before and after.
- V-GOLDEN: all eight cases for T005-T006 (shared rendering path).
- V-LIVE: [live-editor-check](../../../.agents/procedures/live-editor-check.md): Play/Stop ten times (one pool), the 50k forest, a large scene with asset browsing and material edits.

## Risks

- Scheduler bugs (re-entrant `WaitForJobs`, lost wake-ups) are hard to catch without ThreadSanitizer.
- enkiTS's macOS path is tested less often; M46 runs the job tests on the Mac.
- Async loading touches undo, previews and material edits; edits stay on resident handles.
- If M43 or M44 slips, residency falls back to synchronous loading after asking the human.

## Human demo

At M45 convergence (T008), on the RX 7900 XTX:

1. `./scripts/dev.ps1 editor -Scene <forest scene>` on a temp Sandbox copy holding a scattered forest of 50,000 trees.
2. Press Play and walk the character into trunks. Expected: Play starts within the recorded time; collisions hold; the log shows one job pool and no thread creation on Play.
3. Browse the asset browser and open material previews. Expected: assets load without hitches above the stated upload budget; the residency figures (resident, budget, evictions) appear in the log or Renderer tab.
4. Read the world-partition ADR and its float-error table.
5. Caveat: real GPU needed; Debug and Release timings differ.
