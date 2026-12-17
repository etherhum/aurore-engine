# ADR-0044: One graph-built frame pipeline and quality profiles (M44)

Status: ACCEPTED (2026-12-17)

- **Approval evidence:** the human's decision batch of 2026-12-17 (`/objective` "architecture and cleanup (M42-M45)"), recorded verbatim in [0043 spec](../../.specify/specs/0043-architecture-layering/spec.md#objective-and-decision-batch). Answers: D3 "Full RDG now" and, on the redraft, D3a "Only where it's faster (Recommended)" (a pass runs async only where its measured GPU time improves).
- **Research:** [0045 research](../../.specify/specs/0045-graph-frame-pipeline/research.md); audit findings RND-1, RND-4, RND-5, RND-7, RND-8, RND-9, RND-12, RHI-5 ([audit](../audit/2026-12-codebase-audit.md)); [KI-0003](../known-issues.md).
- **Amends:** [ADR-0006](ADR-0006-render-graph-synchronization.md) (graph scope and ownership of synchronization). Builds on [ADR-0043](ADR-0043-backend-neutral-rhi.md).

## Context

The editor viewport and asset previews draw through a hand-sequenced direct path; only `lighting_demo` uses the render graph, which handles images only and lacks vegetation, grass, sky and fog. The renderer and editor hold 54 manual barrier calls against 2 in the graph, and track 8 resource states by hand. Attachments have no load/store choice, which matters on Apple's tile GPUs. `scene_renderer.cpp` is 2,416 lines with about 100 members. Every cost is a compile-time constant: no quality profile. Meshes are not culled, and each of 4 shadow cascades redraws every caster. The sky environment rebuild blocks the CPU in `begin_frame` when the sun moves.

## Problem

How should the frame be built so that one path serves the editor, previews and samples, lowers to Vulkan barriers and to Metal encoders and load/store actions, and scales by configuration?

## Options

- **Graph scope:** (A) an RDG-style API on the existing compiler with pooled transients, aliasing and async compute later; (B) a minimal extension; (C) full RDG with aliasing and async compute now.
- **Migration:** (A) the whole frame on the graph first (unmigrated features as opaque passes), then features one group at a time; (B) feature modules first on the direct path; (C) one big rewrite.
- **Module shape:** (A) one class per feature with `prepare` and `add_passes`; (B) free functions over one central resource struct; (C) file split only.
- **Quality:** a `QualityProfile` with Low, Medium, High, Ultra; switched at runtime or at restart; persisted per machine, per project, or not at all.
- **Culling:** (A) CPU frustum and per-cascade culling now; (B) GPU-driven now; (C) none.
- **Render scale, TAA, upscalers:** in or out of M44. **Sky rebuild:** in-frame and time-sliced, in-frame only, or out of scope.

## Decision

1. **Graph v2 (Frostbite FrameGraph / Unreal RDG, complete).** Typed image and buffer resources; transient resources declared by description; imported and exported resources with a declared final state, replacing the hand-tracked states. Pass kinds `Raster` (the graph begins and ends rendering from declared attachments with load, store, clear or discard), `Compute`, `AsyncCompute` and `Copy`; the full usage set (storage read/write, sampled per stage, indirect, vertex/index, attachment); mip and layer ranges; pass culling with a never-cull flag; an assert on cycles; one debug label and timestamp per pass. The RHI gains attachment load/store/discard. Hazards lower to batched Synchronization2 barriers on Vulkan and to encoder boundaries, load/store actions and barriers or fences on Metal.
   - **Transient memory aliasing.** The graph computes each transient's first and last use and places transients with disjoint lifetimes in shared memory blocks (VMA placed allocations on Vulkan, aliasable `MTLHeap` resources on Metal), with aliasing barriers and an initial discard or clear for every aliased resource. A debug mode disables aliasing (pooling only) and another clobbers transient contents, so a pass that reads stale data shows up. Persistent resources (fog history, lookups, shadow map) are never aliased.
   - **Async compute.** The RHI exposes a second queue when `capabilities()` reports one (a dedicated compute family on Vulkan; a second `MTLCommandQueue` on Metal) and cross-queue waits through timeline semaphores. The graph schedules `AsyncCompute` passes on it, inserting a fence after the last graphics producer and before the first graphics consumer, with queue-ownership transfers or concurrent sharing chosen per resource. Without a second queue, or when disabled, they run on the graphics queue in graph order. A pass is marked async only when its measured GPU time improves; candidates are light culling, sky and aerial-perspective lookups and fog injection, overlapping shadow rendering.
   - Both features land after the frame is fully on the graph (no manual barrier left), and each must keep the golden suite at zero changed pixels with the feature on and off.
2. **Migration: graph first.** One graph per view builds the whole frame; unmigrated features run as opaque passes that keep their own barriers on resources the graph does not track. The editor viewport and asset previews import the graph's exported output; the direct public API is deleted in the same step (KI-0003's viewport part closes). Features then move group by group, each deleting its manual barriers, until no manual barrier remains in the renderer or editor. Every step keeps the golden suite at zero changed pixels; a change stops the task for the human.
3. **Feature modules.** `ShadowFeature`, `LightCullingFeature`, `SceneOpaqueFeature`, `PostFeature`, `AtmosphereFeature`, `FogFeature`, `TerrainFeature`, `VegetationFeature`, `GrassFeature`: each has `prepare(const FrameView&, const QualityProfile&)` and `add_passes(RenderGraph&, FrameTextures&)` and owns its persistent GPU resources (RAII). Per-frame shared handles travel in one typed `FrameTextures` struct. `SceneRenderer` orchestrates.
4. **Quality profiles.** A `QualityProfile` value with named groups (shadows, fog, sky, terrain, vegetation and grass, later residency budgets). Levels Low, Medium, High, Ultra; today's values are High, so the goldens stay identical. The default comes from `capabilities()` and the memory budget (no separate Mac profile). Switching happens at a frame boundary without restart, recreating sized resources through deferred destruction; a failure keeps the previous profile. The choice persists in per-machine user settings, outside the project and scene, with an editor menu and an automation command so golden runs pin it. Shader-side maxima stay compile-time with runtime active counts.
5. **Culling.** CPU frustum culling of meshes and per-cascade caster culling now, with local bounds carried from mesh upload into each draw. GPU-driven mesh culling (multi-draw-indirect, Hi-Z) comes later under its own ADR.
6. **Render scale, TAA and upscalers are out of M44.** The view description keeps render size and output size as separate fields (equal today).
7. **Sky environment.** The rebuild becomes graph compute passes (no CPU stall, same frame index, goldens identical), then later rebuilds are time-sliced into a second environment swapped when complete, as Unreal's real-time sky capture does.

## Consequences

- One frame path for the editor, previews and samples; the Metal backend lowers one description.
- `SceneRenderer` shrinks to orchestration; adding clouds or particles means one module.
- Quality scales by profile; an animated sun no longer stutters; shadow draws drop.
- Transient memory shrinks where lifetimes allow; independent compute overlaps graphics on GPUs with a compute queue. The RHI gains a second queue and cross-queue synchronization (an addition to ADR-0043's single-queue upload service, which may later use the same mechanism).
- The research samples (`volume_demo`, `atmosphere_check`) move to the graph or keep a documented exemption.
- Wrong `DontCare` store ops would lose data on tile GPUs without showing on the RX 7900 XTX: tests assert the derived store ops, and Metal validation re-checks them in M47.

## Rejected alternatives

- A minimal extension: callers keep beginning rendering, so Metal lowering would need a second redesign.
- Pooled transients only, aliasing and async compute later (the research's recommendation): less risk, but the human chose the complete graph now (2026-12-17), so the Metal backend lowers the final graph once. The research's cautions stay as acceptance conditions: Halcyon measured about 5% overhead from fine-grained aliasing on PC drivers, so aliasing granularity is measured, and async passes are enabled only where timings improve.
- Modules first on the direct path: every module would be written twice. A big-bang rewrite: unreviewable.
- A separate Mac profile or project-level quality: wrong for one project used on an RX 7900 XTX and an M2 Pro.
- GPU-driven culling now: needs indirect paths per backend before Metal exists. TAA now: jitter, motion vectors and history in every pass, and golden tolerances would change.

## Future reconsideration criteria

- Aliasing costs more than it saves at the target resolutions, or async compute shows no gain on either backend (both can be switched off without changing modules).
- A frame budget is missed at the target resolution (render scale, upscalers: FSR, MetalFX).
- Scenes outgrow CPU culling (GPU-driven culling ADR).
