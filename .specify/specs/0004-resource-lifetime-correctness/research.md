# Research: 0004 — Resource Lifetime Correctness (M4)

Researched: 2026-08-26. Priority given to official Vulkan documentation
(Khronos/LunarG), Vulkanised 2026 conference material, and one
production engine fix (RetroArch) as a concrete real-world case study,
per AGENTS.md Section 6.

## The problem (TD-0002, already diagnosed in M3)

`VulkanBindlessDescriptors::destroy_texture` (called from
`VulkanDevice::destroy_texture`) currently frees the bindless slot
allocator index and destroys the underlying `VkImage`/`VkImageView`
immediately, synchronously, at the point of the call — with no check
for whether a still in-flight command buffer (recorded in a previous
frame, not yet finished executing on the GPU) references that texture
via the bindless descriptor set. The same immediate-destroy pattern
exists for `destroy_buffer` and `destroy_pipeline`
(`engine/rhi/vulkan/src/vulkan_device.cpp`).

This is inert today only because M3 never calls these destroy methods
except at final shutdown, after `Device::wait_idle()`. The moment
Phase 6 (Materials) creates/destroys textures or buffers while the
engine is running (material hot-swap, asset unload, LOD changes), this
becomes a real GPU-side use-after-free: a command buffer still
executing on the GPU can sample a descriptor slot pointing at a
destroyed `VkImageView`, or execute a draw referencing a destroyed
`VkBuffer`.

## Standard solution: fence-gated deferred deletion queue

This is a well-documented, widely used pattern — not something to
design from scratch:

- **Official Vulkan documentation project** ("Resource Lifetimes: Safe
  Reuse Without deviceWaitIdle()", vulkan.lunarg.com /
  github.khronos.org tutorial, 2026): resources scheduled for
  destruction are pushed to a deferred-delete list tagged with the
  point (frame index, fence, or timeline value) at which they become
  safe to destroy; a `gc()`/flush step run periodically (this
  tutorial's advanced version uses a timeline semaphore counter,
  see below) destroys anything whose tag has been reached.
- **Vulkanised 2026 talk "Solving All Synchronisation Problems with
  Timeline Semaphores"** (Devsh/LunarG): confirms "Deletion Queues"
  (`std::deque<callback_t>`) as the standard idiom — push a deletion
  callback, wait for the relevant sync primitive, then flush. Also
  documents the exact hazard this milestone fixes: "Destroy resource
  that's in use by the GPU… CRASH! Invalid Command Buffer."
- **Concrete, fence-based (not timeline-semaphore-based) production
  case study**: RetroArch's Vulkan backend
  (`libretro/RetroArch` commit e537127, "VULKAN: Deferred texture
  deletion — avoid vkQueueWaitIdle stalls") fixes the *exact* problem
  TD-0002 describes, using a **per-frame-slot deferred deletion list**
  gated on the *existing* per-frame-in-flight fence — no timeline
  semaphore needed. Quote: "A texture last drawn in frame N is
  unloaded during frame N or later. The unload tags the resources on
  slot S = current_frame_index. The resources are freed when slot S is
  reused (frame S + num_swapchain_images), after waiting on fence F(S).
  Since frame N was submitted no later than frame S, and fences signal
  in submission order, F(S) implies F(N) has already signalled. The GPU
  is guaranteed done with the texture. Spec-level guarantee, no
  driver-dependent behavior." This is a Vulkan 1.0-compatible pattern
  (no extensions required beyond what M2/M3 already use).

## Decision: fence-based per-frame-slot deferred deletion, not timeline semaphores

Two viable designs were compared:

1. **Timeline-semaphore-based GC** (per the official Vulkan tutorial's
   more advanced treatment): tag each resource with the exact
   monotonic timeline value at which it was last used; a `gc()` step
   compares against `vkGetSemaphoreCounterValue`. More precise
   (destroys as soon as truly safe, not tied to a fixed frame-in-flight
   count), and is the direction the tutorial explicitly recommends
   moving toward for a "Master Clock" unifying all synchronization.
2. **Fence-based per-frame-slot deferred deletion** (RetroArch's fix,
   and the simpler form the same official tutorial series describes
   first, before introducing timeline semaphores): defer destruction to
   the point where the *current* frame slot's own in-flight fence has
   already been waited on — which M2/M3's `VulkanFrameContext` already
   does every frame (`wait_and_reset_in_flight_fence()`). Destroy a
   resource queued at frame slot S once slot S comes around again
   (`kMaxFramesInFlight` frames later) and its fence wait has
   completed.

**Decision: fence-based per-frame-slot deferred deletion (option 2).**
Reasoning: M2/M3's entire synchronization model (`VulkanFrameContext`,
per-frame fences, binary semaphores) is fence-based, not
timeline-semaphore-based — introducing timeline semaphores now would be
a synchronization-model change far larger in scope than "fix resource
lifetime," and ADR-0006 already fixed the RHI/Render-Graph
synchronization split around raw Synchronization2 primitives without
timeline semaphores. Migrating to timeline semaphores is a legitimate
*future* improvement (more precise reclamation, useful once async
transfer/compute queues exist — Phase 4b) but is out of scope here per
"don't build ahead of need": M4's job is closing a diagnosed
correctness gap with the simplest correct mechanism that fits the
existing frame-sync model, not redesigning that model.

## Scope: textures, buffers, and pipelines

TD-0002 explicitly calls out textures (bindless slot reuse). The same
immediate-destroy hazard exists structurally for:
- **Buffers** (`Device::destroy_buffer`) — no bindless slot to worry
  about, but a buffer can still be referenced by an in-flight command
  buffer's vertex/index binding or (once R7/buffer-device-address
  vertex-pulling from spec 0003 is eventually used) a push-constant
  pointer.
- **Pipelines** (`Device::destroy_pipeline`) — a command buffer can
  still be executing with a bound pipeline that's been destroyed.

ROADMAP.md's Phase 4 wording explicitly says "generalized create/
destroy paths for textures **and buffers**" — pipelines aren't
mentioned by name, but the identical hazard applies, and generalizing
the *mechanism* (one deferred-deletion queue keyed by resource type)
rather than writing a texture-specific fix is barely more work and
avoids leaving an identical, undiagnosed sibling bug for Phase 6 to
rediscover independently. Scope this milestone to cover all three
(textures, buffers, pipelines) via one shared mechanism.

## Non-goals for M4 (confirmed against ROADMAP.md's Phase 4/4b split)

- **Streaming, async transfer queue, staging uploads at scale**:
  explicitly deferred to Phase 4b (see PROJECT_STATUS.md's 2026-08-26
  roadmap-change note) — no real multi-asset scene exists yet to design
  a streaming/eviction policy against.
- **Timeline semaphores**: not needed for this fix (see decision
  above); revisit if/when Phase 4b's async transfer queue makes
  cross-queue synchronization complex enough to justify the larger
  design change.
- **Resource pooling/reuse (recycling memory instead of
  destroy-then-recreate)**: the Vulkanised talk and RetroArch case study
  both mention pooling as a further optimization ("Don't need to fully
  destroy - recycling is an option"). Not needed yet — M4 fixes
  *correctness* (don't destroy while in use), not *performance*
  (avoid the allocate/free churn entirely). Revisit if profiling ever
  shows allocation churn as a bottleneck (Constitution's priority order
  places performance below correctness/architecture).

## Conclusion

M4 should implement a single, shared, fence-gated deferred-deletion
mechanism in the Vulkan RHI backend: destroying a texture, buffer, or
pipeline while the device is "live" (not mid-shutdown) queues the
underlying Vulkan handles into a per-frame-slot deletion list; at the
start of each frame, immediately after that frame slot's in-flight
fence has been waited on (the existing "safe point" M2/M3 already
use for descriptor updates), the deletion list belonging to that same
slot from `kMaxFramesInFlight` frames ago is flushed and its resources
actually destroyed. This closes TD-0002 with the simplest mechanism
consistent with the project's existing fence-based frame
synchronization model, without introducing timeline semaphores,
resource pooling, or any streaming infrastructure — all correctly
deferred to later phases per ROADMAP.md's Phase 4/4b split.
