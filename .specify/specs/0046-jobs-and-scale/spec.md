# Spec: 0046 - Jobs and data at scale (M45 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Purpose and ownership

M45 gives the engine one job pool that Jolt shares, lets a forest of 50,000 trees enter Play, splits the asset system into a CPU asset database and a render-side residency manager that loads and unloads under budget, and drafts the world-partition ADR for the human.

[FEATURES](../../../FEATURES.md) owns F4601; this spec owns the requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state; [ADR-0045](../../../docs/decisions/ADR-0045-jobs-physics-scale-asset-residency.md) owns the design; [research.md](research.md) holds the re-verified findings.

## Requirements

- **R1, job system:** a `core::jobs` API (submit, task graphs with dependencies, parallel-for, wait-with-help, main-thread pinned tasks, a per-OS thread hook) on enkiTS; a frame phase graph; JobSystem v0 and `TrackedAllocator` deleted; `FrameAllocator` as per-frame job scratch; the benchmark with provenance (CORE-3, TD-0004).
- **R2, Jolt on the pool:** one pool for the engine's lifetime, no thread creation per Play, identical transforms with 1 and N workers (CORE-3, ADR-0013 amendment).
- **R3, physics at scale:** capacity from `PhysicsSettings`; tree trunks as one static compound body per terrain tile, batch-added; a kinematic list; the editor's cap read from the backend; a 50,000-tree forest enters Play and the character collides with trunks (CORE-2, ADR-0037 amendment).
- **R4, asset database:** catalog, metadata, import and CPU decode with no RHI link; the glTF importer returns CPU geometry; ids and sidecars unchanged (CORE-4).
- **R5, residency:** ref-counted handles, async decode on the pool, uploads through the upload service under a per-frame budget, LRU eviction under per-profile budgets, unload, fallback textures; previews rebuilt on it; KI-0010's unload residual closed (CORE-4).
- **R6, callers:** the editor, samples, automation and thumbnails use the database and residency; `AssetManager` deleted.
- **R7, world partition:** an ADR proposed to the human with a measured float-error table; no code (CORE-6).

## Architecture approval boundary

- **Approved when D4 is answered:** ADR-0045 (enkiTS dependency, Jolt worker sharing, tile compounds, asset split and residency).
- **Needs the human:** the world-partition ADR itself; a further dependency; a scene or asset format change; mip streaming.

## Bounded non-goals

- No world-partition implementation, no mip streaming, no reflection or system scheduler (CORE-13), no fibers.

## Feature exit criteria

- R1-R7 delivered with tests, benchmarks with provenance, live editor checks, the golden suite unchanged, and the [M45 demo](plan.md#human-demo).
