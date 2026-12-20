# ADR-0006: Render Graph owns synchronization (resolves TD-0001)

Status: ACCEPTED (2026-08-18)
Amended: 2026-10-06 — user-authorized architectural-audit reconciliation
records bounded as-built ownership; not proof of original exception approval.
Amended: 2026-10-09 — include the editor viewport, current compiler limits,
and historical approval boundaries under the same approved reconciliation.
Amendment record: [0016 maintenance spec](../../.specify/specs/0016-development-protocol/spec.md).
Amended: 2026-10-13 — explicit [0018:T001 human receipt](../../.specify/specs/0018-editor-viewport-selection/tasks.md#t001-architecture-approval-receipt-2026-10-13)
accepts only [ADR-0017](ADR-0017-viewport-picking.md)'s auxiliary viewport output
and named synchronous pixel-readback exception; no general graph bypass,
implicit resource-state tracking, queue/thread migration or runtime claim.
Amended: 2026-12-19 — [ADR-0044](ADR-0044-graph-frame-pipeline.md) Decision 1 (approved 2026-12-17)
replaces the compiler domain below; see the [last section](#amendment-2026-12-19-graph-v2).

## Context

ADR-0003 deliberately deferred the exact split of responsibility for
Vulkan synchronization (barriers, layout transitions, semaphores) between
the future Render Graph and the RHI, pending research (tracked as
TD-0001). That research is now done (see
`.specify/specs/0002-vulkan-rhi/research.md`).

## Problem

Who decides *when* and *what* synchronization happens: the RHI (thin
Vulkan wrapper) or the Render Graph (Phase 3, higher-level)?

## Options

- **A — Render Graph owns synchronization entirely.** Passes declare
  which resources they read/write and in what usage. The graph performs
  a topological sort, computes the full barrier/layout-transition
  schedule ahead of time (a "compile" step), and the execution step is a
  trivial playback of precomputed barriers. The RHI only exposes the raw
  primitives (barrier commands, semaphores, fences) — it has no opinion
  about *when* to use them.
- **B — RHI owns synchronization**, exposing a higher-level "resource
  usage" API that inserts barriers just-in-time as resources are bound,
  similar to how legacy immediate-mode APIs behave. Simpler short-term,
  but reintroduces exactly the kind of hidden/implicit behavior Vulkan
  was designed to avoid, and doesn't scale to multi-queue/async-compute
  scenarios or cross-pass optimization (barrier merging, aliasing).
- **C — Hybrid**: RHI owns simple, single-resource transitions (e.g. one
  texture upload), Render Graph owns cross-pass scheduling. Risks an
  unclear boundary and duplicate logic between the two layers.

## Decision

**Option A.** This matches the documented practice of every modern engine
researched (EA Frostbite FrameGraph, Google Filament FrameGraph, O3DE
Atom, Blender's Vulkan backend, and multiple 2025-2026 independent
implementations) and is the only option that scales to the project's
stated ambitions (GPU-driven rendering, async compute, multi-pass
deferred/Forward+ pipelines, temporal techniques).

Concretely:

- The **RHI** exposes raw barrier commands, semaphores, fences, and
  command submission. It does not infer pass dependencies or schedule
  declared graph-resource usages automatically.
- The **Render Graph** compiles the dependencies and resource-state
  transitions declared by its passes, then plays back that schedule
  through RHI primitives. This is the authority boundary, not a claim
  that every lifetime/aliasing optimization envisioned above exists.
- The supported compiler domain is **writers, then readers per resource**:
  writers are ordered by declaration (WAW), and every reader depends on
  the last declared writer (RAW), even if the reader was declared first.
  State transitions are tracked for whole images; cascade layer writes
  followed by one array read do not imply independent per-layer tracking.
  [Compiler](../../engine/render_graph/src/render_graph.cpp) and
  [CPU tests](../../tests/test_render_graph.cpp) establish this limited
  shape, not general read/write/read ping-pong generations or multi-queue
  scheduling. Same-state usages generate no extra barrier; this is not a
  general same-layout memory-hazard solver. Cycles fall back to declaration
  order, not a validated schedule, so callers must stay within the domain.
- M2's manual sample barriers were a pre-graph bootstrap mechanism.
  The current implementation retains three bounded out-of-graph paths:
  1. **Device-owned swapchain boundary.** `VulkanDevice::render_frame`
     acquires the image, records `Undefined -> ColorAttachmentWrite`
     before the callback and `ColorAttachmentWrite -> PresentSrc`
     afterward, and owns acquire/submit/present semaphore/fence flow.
     The graph exposes `import_swapchain_image`, but current Device frame
     orchestration does not delegate acquire/present transitions to it.
     M3's present pass is a no-op sink, not a graph-derived present barrier.
     Do not add a second graph transition for that same boundary.
  2. **Synchronous uploads.** `VulkanResourceManager` records one-time
     staging copies outside frame-graph execution and waits on their
     submission fence before returning. Its texture upload owns
     `Undefined -> TransferDst -> ShaderReadOnly` transitions; the
     buffer staging upload likewise completes synchronously. This
     does not authorize hidden per-pass synchronization or asynchronous
     resource-state tracking in the RHI.
  3. **Editor-owned offscreen viewport.** `ViewportPanel::render` records
     directly into the Device callback's CommandList, not a graph pass.
     It transitions color from `Undefined` after creation (otherwise
     `ShaderReadOnly`) to `ColorAttachmentWrite`, and back to
     `ShaderReadOnly` for ImGui sampling; depth becomes/remains
     `DepthAttachmentWrite`. This is one offscreen scene pass followed by
     tool-UI sampling on the same frame/queue, not a general renderer
     synchronization policy. Resize/destruction waits idle before removing
     the ImGui descriptor registration and destroying the old images.

**Approved viewport/readback extension (2026-10-13):** bounded RHI capability
implementation is recorded in [0018:T003](../../.specify/specs/0018-editor-viewport-selection/tasks.md#atomic-tasks)
(2026-10-14); T003a implements the editor ID image/draw/submitted-frame path;
its ledger owns actual scoped acceptance and publication, not this navigation.
[ADR-0017](ADR-0017-viewport-picking.md) defines exactly one auxiliary RG32
attachment within the same scene draw. Viewport owns its first-use and
explicit attachment write-to-write reuse dependencies; the synchronous
backend readback transaction alone owns attachment-to-transfer-source-to-
attachment restoration, staging transfer-to-host visibility, private fence
wait and noncoherent invalidation. Caller does not duplicate these barriers.
The existing queue/frame/swapchain boundaries remain. This explicit accepted
exception does not alter synchronization authority for graph resources.

As-built evidence: [M3 plan, 2026-08-25](../../.specify/specs/0003-rendering-foundation/plan.md#as-built-t005t014-2026-08-25),
[`VulkanDevice::render_frame`](../../engine/rhi/vulkan/src/vulkan_device.cpp),
[`VulkanResourceManager` upload paths](../../engine/rhi/vulkan/src/vulkan_resources.cpp),
and [graph compiler/playback](../../engine/render_graph/src/render_graph.cpp).
The reconciliation preserves this code; it does not move ownership.

### Provenance and authorization boundary

The original Option A remains the graph-resource ownership decision.
[M3's as-built note](../../.specify/specs/0003-rendering-foundation/plan.md#as-built-t005t014-2026-08-25)
records the device-owned swapchain simplification, not a separate historical
human approval; uploads reuse [M2's synchronous path](../../.specify/specs/0002-vulkan-rhi/spec.md).
[0012 T003](../../.specify/specs/0012-editor-shell/tasks.md) explicitly records
the viewport bypass alongside the 2026-09-11 human-approved
`begin_offscreen_rendering` addition. Its approval text names that RHI
capability; it does **not separately establish approval of a general
graph-bypass policy**. The original 0012 spec/plan described graph rendering;
[ADR-0010](ADR-0010-editor-architecture.md) preserves that discrepancy and
the actual implementation evidence.

[0016's approved reconciliation](../../.specify/specs/0016-development-protocol/spec.md#approval-and-architectural-boundaries)
authorizes accurately documenting and retaining these bounded implemented
paths without a scheduling change. It is not retrospective proof that the
original requirements were met or authorization to widen the exceptions.
Separate historical approval of the viewport bypass remains unestablished.
Current retention of this simple viewport was explicitly approved on
2026-10-09 (“Conserver et documenter”); [ADR-0010](ADR-0010-editor-architecture.md#viewport-deviation-and-approval-boundary)
records the scope and conversation provenance. That approval neither
backdates acceptance nor authorizes a general bypass. Any migration or
expansion of these boundaries needs explicit disposition before code.

## Consequences

- The RHI's public API surface for synchronization must be a thin,
  faithful mapping of Vulkan Synchronization2 concepts (stage masks,
  access masks, layouts) rather than a bespoke abstraction — keeping it
  usable by both hand-written M2 code and the future Render Graph.
- Graph swapchain import/export must coordinate removal of the current
  device-owned transitions rather than duplicating them. Uploads that
  become graph-visible/asynchronous require explicit initial-state and
  queue-ownership contracts first.

## Rejected alternatives

Option B rejected: reintroduces implicit behavior the project explicitly
wants to avoid (Constitution priority on architecture/correctness), and
doesn't scale to GPU-driven/async-compute ambitions in the roadmap.
Option C rejected: unclear ownership boundary is a documented source of
bugs and duplicated logic in the researched prior art.

## Future reconsideration criteria

Revisit when a milestone touches frame orchestration, introduces a
first-class graph swapchain import / `Present` usage, adds multi-queue /
asynchronous uploads, or adds viewport postprocessing/multiple dependent
passes. General ping-pong usage or independent subresource hazards also
require reconsidering the compiler domain. Define one owner per transition
and queue hand-off, and obtain approval for changed boundaries before
implementation; do not duplicate graph and manual barriers.
Also revisit if concrete graph work proves raw RHI primitives insufficient.
The current exceptions are indexed as
[KI-0003](../known-issues.md#ki-0003--out-of-graph-swapchain-and-upload-synchronization).

## Amendment (2026-10-16): scene renderer as single owner of the lighting-pass state

Approved in [ADR-0020](ADR-0020-editor-lit-scene-rendering.md) (0021:T000). The render-graph contract above is unchanged and is not extended (no swapchain import, no compute-to-fragment modelling). The new `engine/scene_renderer` records its passes pass by pass into caller-owned targets: a graph-scheduled caller (`samples/lighting_demo`) keeps the graph as owner of the cascade-layer transitions exactly as today and the renderer only records commands; the editor's direct viewport path (the documented [KI-0003](../known-issues.md#ki-0003--out-of-graph-swapchain-and-upload-synchronization) exception) makes the renderer the single owner of the shadow-map array transitions, the cluster-buffer barriers and the compute-to-fragment barrier, with the editor owning its colour/depth/id images. This is a single-owner contract for one consumer, not general graph-bypass approval. Implementation and acceptance: 0021:T001a/T002/T005.

## Amendment (2026-12-19): graph v2

[ADR-0044](ADR-0044-graph-frame-pipeline.md) Decision 1, implemented by 0045:T001. The authority boundary stands: the graph decides when to synchronize, the RHI only records. This replaces the "supported compiler domain" and the cycle fallback of the Decision:

- **Resources:** images and buffers, imported with an initial and a final state, or transient: described, created from a pool that survives the frame, and exported on request. State is tracked per mip level and layer.
- **Order:** passes run in declaration order, so a resource can be written and read many times. Only a read of something not yet written waits for its writers. A cycle, or a read of contents nobody wrote, throws.
- **Passes:** raster passes declare their targets, and the graph begins and ends the rendering. Compute and copy passes declare their uses. Opaque passes, which recorded their own barriers during the migration, were removed once it ended (0045:T009). A pass whose results nothing uses is dropped.
- **Barriers:** one batch per pass (`CommandList::barriers`), with a barrier after every write, even in the same state. The contents of a cleared or discarded target are not kept.
- **Load and store:** the pass declares the load operation, the graph derives the store operation: a result nothing uses later is discarded.

Unchanged: the device owns the swapchain's acquire and present transitions, and uploads stay outside the graph. The editor's viewport and previews moved into it with 0045:T002. Transient memory aliasing came with 0045:T005a and async compute with 0045:T005b.
