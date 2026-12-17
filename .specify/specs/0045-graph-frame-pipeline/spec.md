# Spec: 0045 - One graph-built frame pipeline (M44 / Phase 0b-architecture)

Status: APPROVED (2026-12-17: the human's decision batch for the `/objective` "architecture and cleanup (M42-M45)", recorded in [0043's spec](../0043-architecture-layering/spec.md#objective-and-decision-batch))

## Purpose and ownership

M44 builds every frame (editor viewport, asset previews, samples) on one render graph that owns synchronization and attachment load/store, splits the renderer into feature modules, adds quality profiles and CPU culling, and removes the blocking sky rebuild. The goldens stay byte-identical until a profile other than High is chosen.

[FEATURES](../../../FEATURES.md) owns F4501; this spec owns the requirements; the [plan](plan.md) owns execution; [tasks](tasks.md) owns task state; [ADR-0044](../../../docs/decisions/ADR-0044-graph-frame-pipeline.md) owns the design; [research.md](research.md) holds the re-verified findings.

## Requirements

- **R1, graph v2:** image and buffer resources, pooled transients, imports and exports with final states, raster, compute and copy passes, attachment load/store/clear/discard in the RHI, full usages, mip and layer ranges, pass culling, a cycle assert, one label and timestamp per pass (RND-1, RHI-5, RND-12).
- **R2, one path:** the editor viewport, asset previews and `lighting_demo` build one graph per view; the viewport imports the graph's output; the direct public API is deleted; KI-0003's viewport part closes (RND-1).
- **R3, feature modules:** each feature owns its persistent resources and adds its passes; no `transition_image` or `memory_barrier` call remains in `engine/scene_renderer` or `editor/` (RND-7, RHI-5).
- **R3a, transient memory aliasing:** transients with disjoint lifetimes share memory (VMA placed allocations; aliasable heaps on Metal later) with aliasing barriers and an initial discard or clear; a debug switch turns aliasing off and another clobbers transient contents; the goldens pass both ways; transient memory before and after is recorded.
- **R3b, async compute:** a second queue when `capabilities()` reports one, cross-queue waits through timeline semaphores, `AsyncCompute` passes scheduled on it with fences at the producer and consumer boundaries and a fallback to the graphics queue; a pass is async only where its measured GPU time improves; the goldens pass with async on and off.
- **R4, culling:** CPU frustum culling of meshes and per-cascade caster culling, with counters (RND-5).
- **R5, quality profiles:** Low, Medium, High, Ultra (High = today); a capability-chosen default; a runtime switch at a frame boundary that keeps the previous profile on failure; persisted per machine; an editor menu and an automation command (RND-4).
- **R6, sky environment:** rebuilt in the frame graph without blocking, then time-sliced into a second environment (RND-8).
- **R7, byte-identical High profile:** the golden suite passes at zero tolerance after every task; any new reference (for example a Low case) is reviewed by the human.

## Architecture approval boundary

- **Approved when D3 is answered:** ADR-0044 (graph API, RHI load/store, transient aliasing, a second queue and async compute, module shape, profile shape and persistence).
- **Needs the human:** render scale or TAA, GPU-driven mesh culling, or any golden reference change.

## Bounded non-goals

- No render scale, TAA or upscalers (RND-9); no GPU-driven mesh culling; no Metal backend.

## Feature exit criteria

- R1-R7 (with R3a and R3b) delivered with tests, live editor checks with clean validation, before/after GPU timings and barrier counts, and the [M44 demo](plan.md#human-demo).
