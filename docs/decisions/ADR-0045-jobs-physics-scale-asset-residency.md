# ADR-0045: Job system, physics at scale and asset residency (M45)

Status: ACCEPTED (2026-12-17)

[ADR-0054](ADR-0054-editor-interface.md) settles Decision 6 on 2026-12-24: a table of fields for the inspector in M49; the scheduler and data-driven actions stay deferred.

- **Approval evidence:** the human's decision batch of 2026-12-17 (`/objective` "architecture and cleanup (M42-M45)"), recorded verbatim in [0043 spec](../../.specify/specs/0043-architecture-layering/spec.md#objective-and-decision-batch). Answer: D4 "enkiTS + residency (Recommended)".
- **Research:** [0046 research](../../.specify/specs/0046-jobs-and-scale/research.md); audit findings CORE-2, CORE-3, CORE-4, CORE-6, CORE-13 ([audit](../audit/2026-12-codebase-audit.md)); KI-0010, TD-0004.
- **Amends:** [ADR-0013](ADR-0013-physics-foundation-integration.md) Decision 1 (Jolt's private worker pool), [ADR-0037](ADR-0037-vegetation-gpu-driven-foliage.md) section 6 (one static body per tree), [ADR-0021](ADR-0021-textured-pbr-material-assets.md) and [ADR-0022](ADR-0022-asset-browser-placement.md) where they bind assets to `AssetManager`.

## Context

The program aims at large simulations (forests of many thousands of trees). Jolt is initialised with `max_bodies = 1024`, the editor refuses Play above the same cap, and every tree is one static body added one at a time, so a forest over about 1,000 trees cannot enter Play. `core::JobSystem` (one mutex queue) has no engine caller; Jolt starts its own pool of at most 2 workers on every Play; everything else runs on the main thread. `AssetManager` is built on `rhi::Device&` and does catalog, import, decode, upload, material editing and previews synchronously, with no unload (KI-0010). Positions are `float`, and no world-partition design exists.

## Problem

Which scheduler, physics representation and asset architecture should the engine adopt so that work runs in parallel, large forests enter Play and assets load and unload under a budget, on Windows now and macOS later?

## Options

- **Scheduler:** (A1) an engine-owned `core::jobs` API on enkiTS (zlib) with Jolt on the same pool; (A2) an in-house work-stealing task graph; (A3) Taskflow; or keep Jolt's private pool.
- **Assets:** (B1) an asset database without RHI plus a render-side residency manager with async decode now; (B2) the same split with synchronous loading; (B3) an unload API only.
- **Physics:** (C1) capacity from settings plus one static compound body per terrain tile for trees; (C2) one body per tree with batch adding; (C3) compounds per spatial cluster.
- **World partition:** (D1) an ADR only in M45; (D2) ADR plus GUID and terrain-tile foundations; (D3) cells and streaming now.
- **Reflection and scheduler (CORE-13):** (E1) deferred to a stage before the M50 editor UI; (E2) field-table reflection now; (E3) all now.

## Decision

1. **Job system.** An engine-owned `core::jobs` API: submit, task graphs with dependency counters, parallel-for, wait-with-help, tasks pinned to the main thread, and a per-OS thread-setup hook (QoS classes on macOS). Backed by enkiTS (vcpkg port `enkits`, zlib), a new dependency approved by this ADR; the backend can be replaced without touching callers. A fixed frame phase graph (input, simulation, physics, transforms, render preparation) runs on it. `FrameAllocator` becomes the per-frame job scratch allocator; `TrackedAllocator` and JobSystem v0 are deleted. The benchmark records provenance (TD-0004).
2. **Jolt on the shared pool** (amends ADR-0013 Decision 1). A `JobSystemWithBarrier` adapter (Godot's approach) runs Jolt on the engine pool, created once for the engine's lifetime instead of per Play. Tests cover nested waits and identical transforms with 1 and N workers.
3. **Physics capacity** (amends ADR-0037 section 6). Bodies, pairs, contacts and the temp allocator come from `PhysicsSettings`, sized from the scene with headroom; the editor's duplicate cap reads the backend. Tree trunks are grouped into one `StaticCompoundShape` body per fixed terrain tile (for example 64 m, aligned with future world cells), batch-added, then the broad phase is optimised; a sub-shape-to-instance table keeps per-tree identity. `run_tick` walks a separate kinematic list. The target is a 50,000-tree forest entering Play.
4. **Assets split.** `assets` becomes an asset database: catalog, metadata, import and authoring, CPU decode to CPU meshes, images and material assets, with no RHI link. A render-side residency manager owns GPU objects through ref-counted handles (requested, loading, resident, failed), decodes on the job pool, uploads through ADR-0043's upload service under a per-frame upload budget, evicts least-recently-used unreferenced items under budgets carried by `QualityProfile` (ADR-0044; memory and bindless slots) and exposes unload. Fallback textures cover loading. The editor's material edits operate on resident handles. Mip streaming is out of scope (whole-asset residency). `AssetManager` is deleted after the callers move.
5. **World partition:** an ADR drafted in M45 for the human, with no code: cells, chunked scene files, persistent GUIDs, terrain tiles, HLOD, streaming sources, and the precision choice (recommended inside it: double-precision world positions with camera-relative float rendering, as Unreal's Large World Coordinates, rather than origin rebasing), plus a measured float-error table at 1, 5, 20 and 100 km.
6. **CORE-13 is deferred** to a stage before the M50 editor UI rewrite, its main consumer; MSVC has no C++26 reflection yet.

## Consequences

- One worker pool for the engine; no thread creation per Play; Jolt's scheduling becomes the engine's responsibility (re-entrancy and deadlock risks covered by stress tests; there is no ThreadSanitizer on the Windows toolchain).
- A new dependency (enkiTS) and its macOS path must be checked in M46.
- Forests far above 1,000 trees enter Play; felling a tree later rebuilds one tile.
- Assets load asynchronously and unload under budget; the 1,024-texture and 256-material limits become budgets instead of hard failures; the asset library no longer links the renderer.
- M45 depends on M43's upload service and M44's `QualityProfile`. If they slip, synchronous loading (B2) is the fallback, decided with the human.

## Rejected alternatives

- In-house work stealing: lock-free correctness is costly to prove without ThreadSanitizer, about twice the effort. Taskflow: allocation per task and no documented main-thread pinning. oneTBB: heavy, uncertain static and macOS status. Fibers now: per-OS context switching and thread-local storage hazards (they can come later behind the same API).
- One body per tree: memory and Play-start time grow per tree; a million instances stay out of reach. Clusters: do not align with streaming cells.
- Synchronous residency: load hitches on large projects. An unload API only: the god class and the RHI link stay, blocking the Metal layering.
- World partition now: too large next to the rest, and needs async residency first.

## Future reconsideration criteria

- enkiTS fails on macOS or a measured need for fibers appears.
- Tree felling or editing during Play makes tile rebuilds costly.
- Texture memory requires mip-level streaming.
- The world-partition ADR is accepted (its implementation becomes a stage of its own).

## As built by 0046:T005 (2026-12-20): Decision 4, residency

- [`ResidencyManager`](../../engine/residency/include/aurore/residency/residency_manager.hpp) implements the handles, states, budgets, eviction and unload. A decode runs as a `background` job, a third affinity of the pool: workers take it last, a thread waiting for other work never does, and `run_frame` does not wait for it. At most four loads are in flight.
- The upload budget is never exceeded by `update()`. A texture larger than what is left is uploaded in rows over several frames through two additive `rhi::Device` calls, `begin_texture` and `upload_texture_rows`; `create_texture` is built on them. `finish()` ignores the budget: it serves an explicit user action that needs its result, such as placing a model or choosing a texture.
- A material takes its slot when its file is read and draws with the slots' neutral values until its textures arrive; this is the fallback, so no placeholder texture exists.
- `QualityProfile::residency` carries the budgets: 512 MiB, 1.5, 3 and 6 GiB of textures and meshes; 2,048, 4,096, 8,192 and 16,384 texture slots; 4, 8, 8 and 8 MiB per frame. Assets in use may exceed memory and slots, with one warning. `kMaxMaterials` is 1,024.
- Outside the budget: the scene environment, terrain and vegetation buffers, and render targets.
- ADR-0022 section 3 is replaced: a preview holds a residency handle instead of a transient scope, and keeps the reserve of 32 textures and 8 materials.

## As built by 0047:T005 (2026-12-22): Decision 1 on macOS

- A null `Settings::on_worker_start` selects the platform's own setup: workers run at `QOS_CLASS_USER_INITIATED` on macOS, and Windows needs none. A function replaces that setup. Apple describes this class as aiming for throughput, below the class kept for the main thread. It changes [no benchmark](../performance/macos-cpu-baseline.json) measurably.
- Background jobs share the workers and so their class: enkiTS priorities order them, not macOS.
- The enkiTS check on arm64 found one ordering gap in graph joins, closed in `Pool::run` ([TD-0012](../technical-debt.md)).
