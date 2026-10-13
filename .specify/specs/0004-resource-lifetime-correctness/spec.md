# Spec: 0004 — Resource Lifetime Correctness (M4)

Status: COMPLETE — historical implementation and closure per tasks.md; approval records remain below (reconciled 2026-10-06).

## Summary

Fix TD-0002 (`docs/technical-debt.md`): destroying a texture, buffer, or
pipeline while the device is live currently destroys the underlying
Vulkan objects immediately, with no guarantee that an in-flight command
buffer isn't still referencing them. Implement a fence-gated deferred-
deletion mechanism so resources are only actually destroyed once it is
provably safe (per research.md's chosen design: per-frame-slot deferred
deletion, gated on the existing per-frame in-flight fence).

## Motivation

Per ROADMAP.md's Phase 4 (redefined 2026-08-25, see PROJECT_STATUS.md's
roadmap-change note): this is a hard, already-diagnosed prerequisite for
Phase 6 (Materials), which will create and destroy textures at runtime
(material assignment/hot-swap, asset unload). Shipping Phase 6 without
this fix would risk a GPU-side use-after-free — not a hypothetical, a
specifically identified hazard (M3's code review, `docs/technical-debt.md`
TD-0002). Constitution Section 6 (Definition of Done) does not permit
shipping a feature with a known critical bug; fixing this now, before
Phase 6 needs it, avoids unplanned mid-feature rework (see the
architect review that split ROADMAP.md's Phase 4).

## Requirements

- R1: Destroying a `Texture`, `BufferHandle`, or `PipelineHandle` via
  `Device::destroy_texture`/`destroy_buffer`/`destroy_pipeline` while
  the device is otherwise operating normally (not during final
  teardown) must not destroy the underlying Vulkan objects
  synchronously. Instead, the destroy call must be safe to issue at any
  time, including while a command buffer that references the resource
  is still in flight.
- R2: The actual Vulkan destruction (`vkDestroyImage`/`vkDestroyImageView`/
  `vmaDestroyImage`, `vkDestroyBuffer`/`vmaDestroyBuffer`,
  `vkDestroyPipeline`) must only happen once it is provably safe — i.e.
  after the frame-in-flight slot that could have last referenced the
  resource has had its fence waited on again (per research.md's chosen
  fence-gated, per-frame-slot deferred deletion design — no timeline
  semaphores).
- R3: Freeing a texture's bindless descriptor slot (the allocator index
  handed out by `BindlessSlotAllocator`) must be deferred using the same
  mechanism — the slot must not be reallocated and rewritten by a new
  texture until the old texture's underlying image is provably no
  longer referenced by any in-flight command buffer (closes TD-0002's
  specific hazard).
- R4: The deferred-deletion mechanism must be a single, shared facility
  usable by all three resource kinds (textures, buffers, pipelines) —
  not three independent, hand-rolled copies of the same logic.
- R5: `Device::wait_idle()` (or equivalent final-shutdown path) must
  flush all pending deferred deletions unconditionally, so no resource
  is ever leaked at shutdown regardless of how recently it was
  destroyed relative to the last frame rendered.
- R6: No observable behavior change for any *existing* code path: M2's
  `triangle_demo` and M3's `textured_mesh_demo` (which never call these
  destroy methods except once at final shutdown) must continue to work
  identically — this is a mechanism addition, not a call-site rewrite of
  existing samples.
- R7: Unit tests must cover the deferred-deletion queue's scheduling
  logic (when is a resource *eligible* to be destroyed, given a frame
  slot and a `kMaxFramesInFlight` count) without requiring a live
  Vulkan device — pure logic, GPU-independent, matching the project's
  existing testing pattern (`test_rhi_types.cpp`, `test_render_graph.cpp`).

## Non-goals (explicitly out of scope for this spec)

- Streaming, async transfer queue, staging uploads at scale — deferred
  to Phase 4b (see ROADMAP.md and PROJECT_STATUS.md's 2026-08-26
  roadmap-change note).
- Timeline semaphores — the existing fence-based frame synchronization
  model (M2/M3) is retained; see research.md's decision rationale.
  Revisit only if Phase 4b's async transfer queue later makes a
  timeline-based model clearly necessary.
- Resource pooling/reuse (recycling underlying GPU memory instead of
  destroy-then-recreate) — this milestone fixes *correctness* (safe
  destruction timing), not *performance* (allocation churn). No
  profiling data currently justifies pooling.
- Any change to the render graph (`engine/render_graph`), the bindless
  descriptor *layout* design, or the RHI's public barrier/sync API —
  M4 only touches *when* destruction actually happens at the backend
  level, not the RHI's synchronization primitives (ADR-0006 unaffected).
- Materials system itself (Phase 6) — M4 only makes runtime create/
  destroy of textures/buffers/pipelines *safe*; it does not add a
  material data model or multi-texture content.

## Acceptance criteria

- A new unit test suite exercises the deferred-deletion queue's pure
  scheduling logic (GPU-independent): given a sequence of "destroy
  requested at frame slot S" events and simulated frame advances,
  assert a resource becomes eligible for actual destruction only after
  its frame slot has cycled back around at least once (i.e. after
  `kMaxFramesInFlight` frame advances from when it was queued), and not
  before.
- A manual/system test demonstrates the fix under real GPU load: a
  modified or new sample creates and destroys a texture (or buffer)
  repeatedly, in a loop, while frames are actively in flight (not just
  once at shutdown) — with Vulkan validation layers enabled — and
  produces zero validation errors/warnings (specifically, no "object in
  use" / "destroyed while referenced" class of validation error).
- `samples/triangle_demo` and `samples/textured_mesh_demo` (M2/M3)
  continue to build, run, and shut down cleanly with zero Vulkan
  validation warnings — no regression.
- All existing unit tests continue to pass (116+ assertions baseline
  from M3, plus M4's new tests).
- `docs/technical-debt.md`'s TD-0002 entry is marked RESOLVED, with a
  brief note on the mechanism used (mirroring how TD-0001 was closed
  via ADR-0006).
